/* WI-FI TRANSFER (owner 2026-11-24): a small file manager for the SD card, in any web browser on the same Wi-Fi
 * (phone, tablet or computer, no app). Browse, upload (several files, with progress), download, delete, new folder.
 *
 * Access: a new 6-digit code for every session, shown on TamaNest's screen and included in its QR link
 * (http://<address>/?k=<code>); the browser then keeps it as a cookie. After 20 wrong codes no more codes are
 * accepted until the session is restarted. The server only runs while the WI-FI TRANSFER screen is open.
 *
 * Memory: SD writes go from an internal, DMA-capable buffer in whole 4 KB sectors, so the SD driver needs no extra
 * internal memory while Wi-Fi runs (that failed once during the update work). TamaNest lends the emulator's memory
 * to Wi-Fi meanwhile (main.c), as for PHONE SETUP. */
#include "file_server.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <strings.h>
#include <sys/stat.h>
#include "esp_http_server.h"
#include "esp_vfs_fat.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "font_p2_woff2.h"
#include "png_out.h"

static const char *TAG = "TamaNest-files";
#define ROOT "/sdcard"
#define FBUF 8192                                   /* transfer buffer: 2 SD sectors */
#define MAX_BAD 20

static httpd_handle_t s_srv;
static char s_code[8];
static uint8_t *s_buf;                              /* used only by the transfer task */
/* Transfers run in their own task so the page stays usable meanwhile (owner 2026-11-24: the page froze during a
 * download - the server answers one request at a time). Queued one after the other. */
typedef struct { httpd_req_t *req; esp_err_t (*fn)(httpd_req_t *); } xfer_job_t;
static QueueHandle_t s_jobs;
static TaskHandle_t s_worker;
static volatile bool s_stopping;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static fs_status_t s_st;

static void st_set(const char *what, const char *name, long done, long total, int busy)
{
    const char *base = name ? strrchr(name, '/') : NULL;
    base = base ? base + 1 : (name ? name : "");
    taskENTER_CRITICAL(&s_mux);
    snprintf(s_st.what, sizeof s_st.what, "%s", what);
    snprintf(s_st.name, sizeof s_st.name, "%s", base);
    s_st.done = done; s_st.total = total; s_st.busy = busy;
    s_st.last_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_mux);
}
static void st_progress(long done)
{
    taskENTER_CRITICAL(&s_mux);
    s_st.done = done; s_st.last_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_mux);
}
static void st_touch(void)
{
    taskENTER_CRITICAL(&s_mux);
    s_st.last_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_mux);
}
void file_server_status(fs_status_t *out)
{
    taskENTER_CRITICAL(&s_mux);
    *out = s_st;
    taskEXIT_CRITICAL(&s_mux);
}

/* ---- helpers ---- */
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static void urldec(char *o, const char *s, size_t n)
{
    size_t k = 0;
    while (*s && k + 1 < n) {
        int c = *s++;
        if (c == '+') c = ' ';
        else if (c == '%' && hexv(s[0]) >= 0 && hexv(s[1]) >= 0) { c = hexv(s[0]) * 16 + hexv(s[1]); s += 2; }
        o[k++] = (char)c;
    }
    o[k] = 0;
}
static bool qarg(httpd_req_t *r, const char *key, char *out, size_t n)
{
    char q[1100], raw[1000];                        /* a 200-byte path is up to 600 characters once %-encoded */
    if (httpd_req_get_url_query_str(r, q, sizeof q) != ESP_OK) return false;
    if (httpd_query_key_value(q, key, raw, sizeof raw) != ESP_OK) return false;
    urldec(out, raw, n);
    return true;
}
/* "/roms/x.bin" style: starts with '/', no "." or ".." parts, no backslash or control characters */
static bool path_ok(const char *p)
{
    size_t l = strlen(p);
    if (p[0] != '/' || l > 200) return false;
    for (const char *c = p; *c; c++) if ((unsigned char)*c < 0x20 || *c == '\\' || *c == ':' || *c == '*' || *c == '?' || *c == '"' || *c == '<' || *c == '>' || *c == '|') return false;
    for (const char *s = p; s; s = strchr(s + 1, '/')) {
        const char *e = strchr(s + 1, '/');
        size_t sl = e ? (size_t)(e - s - 1) : strlen(s + 1);
        if ((sl == 1 && s[1] == '.') || (sl == 2 && s[1] == '.' && s[2] == '.')) return false;
        if (sl == 0 && e) return false;             /* "//" */
    }
    return true;
}
static void full_path(char *out, size_t n, const char *p)
{
    snprintf(out, n, ROOT "%s", p);
    size_t l = strlen(out);
    if (l > strlen(ROOT) + 1 && out[l - 1] == '/') out[l - 1] = 0;
}
static esp_err_t send_json_err(httpd_req_t *r, const char *status, const char *msg)
{
    httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, "application/json");
    char b[160];
    snprintf(b, sizeof b, "{\"error\":\"%s\"}", msg);
    return httpd_resp_sendstr(r, b);
}
static void send_json_str(httpd_req_t *r, const char *t)  /* a JSON string value, escaped */
{
    char b[96]; size_t k = 0;
    b[k++] = '"';
    for (; *t; t++) {
        unsigned char c = (unsigned char)*t;
        if (k > sizeof b - 8) { httpd_resp_send_chunk(r, b, k); k = 0; }
        if (c == '"' || c == '\\') { b[k++] = '\\'; b[k++] = (char)c; }
        else if (c < 0x20) k += snprintf(b + k, sizeof b - k, "\\u%04x", c);
        else b[k++] = (char)c;
    }
    b[k++] = '"';
    httpd_resp_send_chunk(r, b, k);
}

static bool authed(httpd_req_t *r)
{
    if (s_st.bad_codes >= MAX_BAD) return false;
    char v[16]; size_t l = sizeof v;
    esp_err_t e = httpd_req_get_cookie_val(r, "tn", v, &l);
    bool ok = e == ESP_OK && !strcmp(v, s_code);
    ESP_LOGI(TAG, "%s %.40s: cookie %s", r->method == HTTP_POST ? "POST" : "GET", r->uri,
             ok ? "ok" : e == ESP_OK ? "WRONG" : e == ESP_ERR_NOT_FOUND ? "none" : "unreadable");
    return ok;
}
static esp_err_t deny(httpd_req_t *r) { return send_json_err(r, "403 Forbidden", "Please open TamaNest's link again (scan its QR code)."); }

/* ---- pages ---- */
static const char PAGE_CSS[] =
    "<!doctype html><html lang=en><head><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>TamaNest files</title>"
    "<link rel=icon href=\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16' shape-rendering='crispEdges'%3E%3Crect width='16' height='16' rx='3' fill='%23a8d47c'/%3E%3Cpath fill='%231c2a14' d='M6 2h4v1h-4zM5 3h1v1h-1zM10 3h1v1h-1zM4 4h1v1h-1zM6 4h1v1h-1zM11 4h1v1h-1zM4 5h2v1h-2zM11 5h1v1h-1zM3 6h1v1h-1zM5 6h1v1h-1zM12 6h1v1h-1zM3 7h1v1h-1zM12 7h1v1h-1zM3 8h1v1h-1zM12 8h1v1h-1zM2 9h12v1h-12zM2 10h1v1h-1zM4 10h1v1h-1zM6 10h1v1h-1zM9 10h1v1h-1zM11 10h1v1h-1zM13 10h1v1h-1zM3 11h1v1h-1zM5 11h1v1h-1zM7 11h2v1h-2zM10 11h1v1h-1zM12 11h1v1h-1zM4 12h8v1h-8z'/%3E%3C/svg%3E\"><style>"
    "@font-face{font-family:P2;src:url(/p2.woff2) format('woff2')}"
    "body{margin:0;background:#a8d47c;color:#1c2a14;font:16px/1.5 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;padding:18px 14px 40px}"
    "main{max-width:720px;margin:0 auto}"
    "h1{font:1.6rem/1.3 P2,ui-monospace,monospace;margin:4px 0 8px}"
    ".sub{margin:2px 0 14px;color:#34482a}"
    ".band{background:#80a862;border-bottom:3px solid #1c2a14;padding:10px 12px 8px;font:.7rem/1.6 P2,ui-monospace,monospace;overflow-wrap:anywhere}"
    ".band a{color:#1c2a14;text-decoration:none}.band a:hover{text-decoration:underline}"
    ".box{background:#c4e4a0;border:2px solid #1c2a14;border-top:0;padding:10px 12px 12px}"
    ".quick{display:flex;flex-wrap:wrap;gap:6px;margin:0 0 14px}"
    "button,.btn{font:.65rem/1.4 P2,ui-monospace,monospace;background:#1c2a14;color:#a8d47c;border:0;padding:10px 12px 8px;cursor:pointer;text-decoration:none;display:inline-block}"
    ".quick button{background:#c4e4a0;color:#1c2a14;border:2px solid #1c2a14;padding:8px 9px 6px;font-size:.6rem}"
    ".tools{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:8px}"
    ".hint{font-size:.9rem;color:#34482a;margin:0 0 8px}"
    "ul{list-style:none;margin:0;padding:0}"
    "li{display:flex;align-items:center;gap:8px;padding:8px 2px;border-top:1px solid #80a862}"
    "li .n{flex:1;min-width:0;overflow-wrap:anywhere}li .n a{color:#1c2a14;font-weight:700;text-decoration:none}"
    "li .s{color:#34482a;font-size:.85rem;white-space:nowrap}"
    "li .a{display:flex;gap:6px}li .a a,li .a button{padding:7px 8px 5px;font-size:.55rem}"
    "li .a .del{background:#a8321e;color:#fff}"
    ".bar{height:14px;border:2px solid #1c2a14;background:#eef7e2;margin:4px 0 2px}.bar div{height:100%;background:#1c2a14;width:0}"
    "#prog p{margin:6px 0 0;font-size:.9rem}"
    ".drop{outline:3px dashed #1c2a14;outline-offset:-6px}"
    ".note{font-size:.85rem;color:#34482a;margin-top:14px}"
    ".sel{display:flex;flex-wrap:wrap;gap:6px;align-items:center;background:#eef7e2;border:2px solid #1c2a14;padding:8px;margin:0 0 8px}"
    ".sel span{flex:1 1 100%;font:.6rem/1.5 P2,ui-monospace,monospace;overflow-wrap:anywhere}.sel button{padding:7px 8px 5px;font-size:.55rem}"
    "li input[type=checkbox]{width:22px;height:22px;margin:0;flex:none;accent-color:#1c2a14}"
    "input[type=text]{width:100%;box-sizing:border-box;font:inherit;padding:10px;border:2px solid #1c2a14;background:#eef7e2}"
    "</style></head><body><main><h1>TAMANEST</h1>";

static const char PAGE_LOGIN[] =
    "<p class=sub>SD card files</p><div class=band>ACCESS CODE</div><div class=box>"
    "<p class=hint>Type the code shown on TamaNest's WI-FI TRANSFER screen (or scan its QR code).</p>"
    "<form method=get action=/><input type=text name=k inputmode=numeric autocomplete=off maxlength=6>"
    "<p><button type=submit>OPEN</button></p></form></div></main></body></html>";

static const char PAGE_APP[] =
    "<p class=sub>SD card files <span id=free></span></p>"
    "<div class=quick><button data-d=/>ALL</button><button data-d=/roms>ROMS</button><button data-d=/saves>SAVES</button>"
    "<button data-d=/dlc>DLC</button><button data-d=/screenshots>SCREENSHOTS</button><button data-d=/exports>EXPORTS</button>"
    "<button data-d=/update>UPDATE</button></div>"
    "<div class=band id=path></div><div class=box id=box>"
    "<p class=hint id=hint></p>"
    "<div class=tools><label class=btn>UPLOAD FILES<input type=file id=up multiple hidden></label>"
    "<label class=btn>UPLOAD FOLDER<input type=file id=upd webkitdirectory multiple hidden></label>"
    "<button id=nf>NEW FOLDER</button></div><div id=sel></div><div id=prog></div><ul id=list></ul></div>"
    "<p class=note>Tick files or folders to rename, move or copy them: MOVE or COPY, open the folder they should go to, then PASTE HERE.</p>"
    "<p class=note>You can also drop files or whole folders on this page to upload them into the open folder. "
    "Keep TamaNest on its WI-FI TRANSFER screen while you work.</p>"
    "<p class=note>Chrome may call a download insecure. That is because this page uses http: devices on a home "
    "network cannot get the certificate https needs. The file comes straight from your TamaNest, so choose Keep.</p>"
    "</main><script>"
    "var D='/',L=[];function $(i){return document.getElementById(i)}"
    "function E(s){return String(s).replace(/[&<>\"']/g,function(c){return'&#'+c.charCodeAt(0)+';'})}"
    "function F(n){return n>=1073741824?(n/1073741824).toFixed(1)+' GB':n>=1048576?(n/1048576).toFixed(1)+' MB':n>=1024?Math.round(n/1024)+' KB':n+' B'}"
    "function J(d,n){return d=='/'?'/'+n:d+'/'+n}"
    "var H={'/roms':'Your game ROMs (.bin files).','/saves':'TamaNest saves (one per game, plus safety copies). Download them to back them up.',"
    "'/dlc':'DLC files, one folder per game: ID, IDL, PS, 4U, 4UPLUS. Then in the game: quick menu > DLC > ADD FROM SD.',"
    "'/screenshots':'Screenshots (quick menu > SCREENSHOT IN 3S).','/exports':'Exported saves (quick menu > EXPORT SAVE).',"
    "'/update':'Put tamanest.bin here, then on TamaNest: SETTINGS > UPDATE > SD CARD.'};"
    "function load(d){fetch('/api/list?d='+encodeURIComponent(d)).then(function(r){return r.json()}).then(function(j){"
    "if(j.error){alert(j.error);if(d!='/')load('/');return}D=d;L=j.items;"
    "$('free').textContent='- '+F(j.free)+' free of '+F(j.total);"
    "var p=d.split('/').filter(Boolean),h='<a href=# data-d=/>SD CARD</a>',a='';"
    "p.forEach(function(x){a+='/'+x;h+=' / <a href=# data-d=\"'+E(a)+'\">'+E(x.toUpperCase())+'</a>'});$('path').innerHTML=h;"
    "$('hint').textContent=H[d.toLowerCase()]||'';"
    "var it=j.items.slice().sort(function(x,y){return(y.d-x.d)||x.n.toLowerCase().localeCompare(y.n.toLowerCase())}),s='';"
    "if(d!='/')s+='<li><span class=n><a href=# data-d=\"'+E(d.substring(0,d.lastIndexOf('/'))||'/')+'\">.. (up)</a></span></li>';"
    "it.forEach(function(x){var f=J(d,x.n),q=encodeURIComponent(f);"
    "if(x.d)s+='<li><input type=checkbox data-k=1 data-c=\"'+E(f)+'\"><span class=n><a href=# data-d=\"'+E(f)+'\">'+E(x.n)+' /</a></span><span class=a><button class=del data-x=\"'+E(f)+'\">DELETE</button></span></li>';"
    "else s+='<li><input type=checkbox data-k=0 data-c=\"'+E(f)+'\"><span class=n>'+E(x.n)+'</span><span class=s>'+F(x.s)+'</span><span class=a>'"
    "+(/\\.bmp$/i.test(x.n)?'<a class=btn target=_blank href=\"/api/get?inline=1&f='+q+'\">VIEW</a>':'')"
    "+'<a class=btn href=\"/api/get?f='+q+'\" download>DOWNLOAD</a><button class=del data-x=\"'+E(f)+'\">DELETE</button></span></li>'});"
    "if(!it.length)s+='<li><span class=n>(empty folder)</span></li>';$('list').innerHTML=s;bars()})"
    ".catch(function(){alert('TamaNest did not answer. Is its WI-FI TRANSFER screen still open?')})}"
    "document.addEventListener('click',function(e){var t=e.target.closest('[data-d],[data-x],[data-o]');if(!t)return;e.preventDefault();if(t.dataset.o!==undefined)return op(t.dataset.o);"
    "if(t.dataset.d!==undefined)return load(t.dataset.d);var f=t.dataset.x;"
    "if(!confirm('Delete '+f.substring(f.lastIndexOf('/')+1)+'? This cannot be undone.'))return;"
    "fetch('/api/del?f='+encodeURIComponent(f),{method:'POST'}).then(function(r){return r.json()}).then(function(j){if(j.error)alert(j.error);load(D)})});"
    "var C=null,NA='TamaNest did not answer. Is its WI-FI TRANSFER screen still open?';"
    "function S(){return Array.prototype.slice.call(document.querySelectorAll('[data-c]:checked'))}"
    "function bars(){var s=S(),h='';if(s.length){var fo=s.every(function(c){return c.dataset.k=='0'});"
    "h+='<div class=sel><span>'+s.length+' SELECTED</span>'+(s.length==1?'<button data-o=ren>RENAME</button>':'')+'<button data-o=mv>MOVE</button>'+(fo?'<button data-o=cp>COPY</button>':'')+'<button data-o=clr>CLEAR</button></div>'}"
    "if(C){var nm=C.items.map(function(x){return x.n}).join(', ');if(nm.length>70)nm=nm.slice(0,67)+'...';"
    "h+='<div class=sel><span>'+(C.op=='mv'?'TO MOVE':'TO COPY')+' ('+C.items.length+'): '+E(nm)+'</span><button data-o=paste>PASTE HERE</button><button data-o=cancel>CANCEL</button></div>'}"
    "$('sel').innerHTML=h}"
    "function post(u){return fetch(u,{method:'POST'}).then(function(r){return r.json()})}"
    "function op(o){var s=S();"
    "if(o=='clr'){s.forEach(function(c){c.checked=false});return bars()}"
    "if(o=='cancel'){C=null;return bars()}"
    "if(o=='mv'||o=='cp'){C={op:o,items:s.map(function(c){var f=c.dataset.c;return{f:f,n:f.substring(f.lastIndexOf('/')+1),d:c.dataset.k=='1'}})};s.forEach(function(c){c.checked=false});return bars()}"
    "if(o=='ren'){var f=s[0].dataset.c,n=f.substring(f.lastIndexOf('/')+1),rom=s[0].dataset.k=='0'&&/^\\/roms(\\/|$)/i.test(D);"
    "var m=prompt('New name for '+n+':'+(rom?'\\n(A game keeps its save under its file name. Rename its files in SAVES too, or it starts fresh.)':''),n);"
    "if(!m||(m=m.trim())==n)return;if(/[\\/\\\\:*?\"<>|]/.test(m))return alert('A name cannot contain / \\\\ : * ? \" < > |');"
    "return post('/api/move?f='+encodeURIComponent(f)+'&t='+encodeURIComponent(J(D,m))).then(function(j){if(j.error)alert(j.error);load(D)}).catch(function(){alert(NA);load(D)})}"
    "if(o=='paste')paste()}"
    "function paste(){var c=C,i=0,P=$('prog');C=null;bars();"
    "function have(m){return L.filter(function(y){return y.n.toLowerCase()==m.toLowerCase()})[0]}"
    "function next(){if(i>=c.items.length){P.innerHTML='';return load(D)}"
    "var x=c.items[i++],par=x.f.substring(0,x.f.lastIndexOf('/'))||'/',n=x.n,o=0;"
    "if(c.op=='mv'){if(par==D)return next();if(x.d&&(D+'/').toLowerCase().indexOf((x.f+'/').toLowerCase())==0){alert(n+' cannot go inside itself.');return next()}}"
    "else if(par==D){var b=n,e='',k=n.lastIndexOf('.');if(k>0){b=n.slice(0,k);e=n.slice(k)}n=b+' copy'+e;for(var q=2;have(n);q++)n=b+' copy '+q+e}"
    "var h=have(n);if(h){if(h.d||x.d){alert(n+' is already in this folder, so it was left where it was.');return next()}"
    "if(!confirm(n+' is already in this folder. Replace it?'))return next();o=1}"
    "P.innerHTML='<p>'+(c.op=='mv'?'Moving ':'Copying ')+E(n)+' ('+i+' of '+c.items.length+')</p>';"
    "post('/api/'+(c.op=='mv'?'move':'copy')+'?f='+encodeURIComponent(x.f)+'&t='+encodeURIComponent(J(D,n))+(o?'&o=1':'')).then(function(j){if(j.error)alert(n+': '+j.error);next()}).catch(function(){alert(NA);load(D)})}"
    "next()}"
    "$('list').addEventListener('change',bars);"
    "$('nf').onclick=function(){var n=prompt('Name of the new folder:');if(!n)return;"
    "fetch('/api/mkdir?d='+encodeURIComponent(J(D,n.trim())),{method:'POST'}).then(function(r){return r.json()}).then(function(j){if(j.error)alert(j.error);load(D)})};"
    /* (2026-12-22, player: dropping a folder failed) items = [{f: File, p: path below the open folder}]; the folders
     * they need (and empty dropped folders, dirs) are made first - one that is already there is fine */
    "function up(items,dirs){var i=0,P=$('prog'),need={};(dirs||[]).forEach(function(d){need[d]=1});"
    "items.forEach(function(x){var k=x.p.split('/');for(var n=1;n<k.length;n++)need[k.slice(0,n).join('/')]=1});"
    "var mk=Object.keys(need).sort(function(a,b){return a.split('/').length-b.split('/').length||a.localeCompare(b)});"
    "function mkd(){if(!mk.length)return next();var d=mk.shift();P.innerHTML='<p>Making folder '+E(d)+'</p>';"
    "fetch('/api/mkdir?d='+encodeURIComponent(J(D,d)),{method:'POST'}).then(function(r){return r.json().then(function(j){"
    "if(j.error&&r.status!=409){alert('Could not make the folder '+d+': '+j.error);return load(D)}mkd()})})"
    ".catch(function(){alert('TamaNest did not answer. Is its WI-FI TRANSFER screen still open?');load(D)})}"
    "function next(){if(i>=items.length){setTimeout(function(){P.innerHTML=''},4000);return load(D)}var it=items[i++],f=it.f;"
    "if(it.p.indexOf('/')<0&&L.some(function(x){return!x.d&&x.n.toLowerCase()==f.name.toLowerCase()})&&!confirm(f.name+' is already there. Replace it?'))return next();"
    "P.innerHTML='<p>Uploading '+E(it.p)+' ('+i+' of '+items.length+')</p><div class=bar><div id=b></div></div><p id=pt></p>';"
    "var x=new XMLHttpRequest();x.open('POST','/api/put?f='+encodeURIComponent(J(D,it.p)));"
    "x.upload.onprogress=function(e){if(e.lengthComputable){$('b').style.width=(100*e.loaded/e.total)+'%';$('pt').textContent=F(e.loaded)+' of '+F(e.total)}};"
    "x.onload=function(){var j={};try{j=JSON.parse(x.responseText)}catch(e){}"
    "if(x.status!=200){alert('Could not upload '+it.p+': '+(j.error||x.status));return load(D)}next()};"
    "x.onerror=function(){alert('Upload of '+it.p+' was cut off. Is TamaNest still on its WI-FI TRANSFER screen?');load(D)};"
    "x.send(f)}mkd()}"
    "function ok(n){return n.charAt(0)!='.'}"   /* (macOS ._ files and .DS_Store stay behind) */
    "$('up').onchange=function(){up(Array.prototype.map.call(this.files,function(f){return{f:f,p:f.name}}).filter(function(x){return ok(x.f.name)}));this.value=''};"
    "$('upd').onchange=function(){up(Array.prototype.map.call(this.files,function(f){return{f:f,p:f.webkitRelativePath||f.name}})"
    ".filter(function(x){return x.p.split('/').every(ok)}));this.value=''};"
    "function walk(en,base,items,dirs){return new Promise(function(res){"
    "if(!ok(en.name))return res();"
    "if(en.isFile)return en.file(function(f){items.push({f:f,p:base+en.name});res()},function(){res()});"
    "var p=base+en.name;dirs.push(p);var rd=en.createReader(),all=[];"
    "(function more(){rd.readEntries(function(es){if(!es.length)return Promise.all(all.map(function(c){return walk(c,p+'/',items,dirs)})).then(res);"
    "all=all.concat(Array.prototype.slice.call(es));more()},function(){res()})})()})}"
    "var B=document.body;B.addEventListener('dragover',function(e){e.preventDefault();B.classList.add('drop')});"
    "B.addEventListener('dragleave',function(){B.classList.remove('drop')});"
    "B.addEventListener('drop',function(e){e.preventDefault();B.classList.remove('drop');var dt=e.dataTransfer,ens=[];"
    "if(dt.items)for(var k=0;k<dt.items.length;k++){var g=dt.items[k].webkitGetAsEntry&&dt.items[k].webkitGetAsEntry();if(g)ens.push(g)}"
    "if(!ens.length){if(dt.files.length)up(Array.prototype.map.call(dt.files,function(f){return{f:f,p:f.name}}));return}"
    "var items=[],dirs=[];Promise.all(ens.map(function(en){return walk(en,'',items,dirs)})).then(function(){if(items.length||dirs.length)up(items,dirs)})});"
    "load('/')</script></body></html>";

static esp_err_t h_root(httpd_req_t *r)
{
    st_touch();
    char k[16];
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    if (qarg(r, "k", k, sizeof k)) {                /* from the QR link or the code form */
        if (s_st.bad_codes < MAX_BAD && !strcmp(k, s_code)) {
            char c[64];
            snprintf(c, sizeof c, "tn=%s; Path=/; HttpOnly; SameSite=Lax", s_code);
            httpd_resp_set_hdr(r, "Set-Cookie", c);
            httpd_resp_set_status(r, "302 Found");
            httpd_resp_set_hdr(r, "Location", "/");   /* the code does not stay in the address bar */
            ESP_LOGI(TAG, "Access code ok: cookie set");
            return httpd_resp_send(r, NULL, 0);
        }
        taskENTER_CRITICAL(&s_mux); s_st.bad_codes++; taskEXIT_CRITICAL(&s_mux);
        ESP_LOGW(TAG, "Wrong access code (%d)", s_st.bad_codes);
    }
    const bool ok = authed(r);                      /* before replying: httpd forgets the request headers then */
    httpd_resp_set_type(r, "text/html");
    httpd_resp_send_chunk(r, PAGE_CSS, HTTPD_RESP_USE_STRLEN);
    if (ok) httpd_resp_send_chunk(r, PAGE_APP, HTTPD_RESP_USE_STRLEN);
    else if (s_st.bad_codes >= MAX_BAD)
        httpd_resp_sendstr_chunk(r, "<div class=band>LOCKED</div><div class=box><p>Too many wrong codes. Close WI-FI TRANSFER "
                                    "on TamaNest and open it again.</p></div></main></body></html>");
    else httpd_resp_send_chunk(r, PAGE_LOGIN, HTTPD_RESP_USE_STRLEN);
    return httpd_resp_send_chunk(r, NULL, 0);
}

static esp_err_t h_list(httpd_req_t *r)
{
    if (!authed(r)) return deny(r);
    st_touch();
    char d[256], full[300];
    if (!qarg(r, "d", d, sizeof d)) strcpy(d, "/");
    if (!path_ok(d)) return send_json_err(r, "400 Bad Request", "Not a valid folder name.");
    full_path(full, sizeof full, d);
    errno = 0;
    DIR *dir = opendir(full);
    if (!dir && errno != ENOENT) {
        ESP_LOGW(TAG, "Could not open a folder: %s (internal RAM free %u, largest %u)", strerror(errno),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        return send_json_err(r, "500 Internal Server Error", "TamaNest could not read the SD card just now. Please try again.");
    }
    if (!dir) return send_json_err(r, "404 Not Found", "That folder is not there any more.");
    uint64_t tot = 0, fr = 0;
    esp_vfs_fat_info(ROOT, &tot, &fr);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    char b[96];
    snprintf(b, sizeof b, "{\"total\":%llu,\"free\":%llu,\"items\":[", (unsigned long long)tot, (unsigned long long)fr);
    httpd_resp_sendstr_chunk(r, b);
    struct dirent *e;
    bool first = true;
    char fp[300 + 260];
    int n = 0, err = 0;
    for (;;) {
        errno = 0;                                   /* (2026-12-23) a failed read used to look like the end of the folder: */
        e = readdir(dir);                            /*  a player saw an empty SD card (low memory while Wi-Fi was on?) */
        if (!e) { err = errno; break; }
        if (e->d_name[0] == '.') continue;          /* hidden files (e.g. macOS "._" copies) */
        n++;
        struct stat st;
        snprintf(fp, sizeof fp, "%s/%s", full, e->d_name);
        bool isdir = e->d_type == DT_DIR;
        long sz = 0;
        if (!isdir && stat(fp, &st) == 0) sz = (long)st.st_size;
        httpd_resp_sendstr_chunk(r, first ? "{\"n\":" : ",{\"n\":");
        first = false;
        send_json_str(r, e->d_name);
        snprintf(b, sizeof b, ",\"s\":%ld,\"d\":%d}", sz, isdir ? 1 : 0);
        httpd_resp_sendstr_chunk(r, b);
    }
    closedir(dir);
    if (err) {
        ESP_LOGW(TAG, "Folder listing stopped after %d entries: %s (internal RAM free %u, largest %u)", n, strerror(err),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        httpd_resp_sendstr_chunk(r, "],\"error\":\"TamaNest could not read this folder from the SD card. Please try again. "
                                    "If it keeps happening, close WI-FI TRANSFER, restart TamaNest and open it again.\"}");
        return httpd_resp_send_chunk(r, NULL, 0);
    }
    ESP_LOGI(TAG, "Listed a folder (%d entries)", n);
    httpd_resp_sendstr_chunk(r, "]}");
    return httpd_resp_send_chunk(r, NULL, 0);
}

/* Download. Sent with our own headers so the browser knows the size (progress) - httpd's own replies are chunked. */
static esp_err_t do_get(httpd_req_t *r)
{
    char f[256], full[300], tmp[8];
    if (!qarg(r, "f", f, sizeof f) || !path_ok(f)) return send_json_err(r, "400 Bad Request", "Not a valid file name.");
    full_path(full, sizeof full, f);
    int fd = open(full, O_RDONLY);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) != 0 || S_ISDIR(st.st_mode)) { if (fd >= 0) close(fd); return send_json_err(r, "404 Not Found", "That file is not there any more."); }
    const bool inl = qarg(r, "inline", tmp, sizeof tmp);
    const char *base = strrchr(f, '/') + 1;
    const size_t bl = strlen(base);
    const bool bmp = bl > 4 && !strcasecmp(base + bl - 4, ".bmp");
    char hdr[1000], fn[640];                        /* fn: the name %-encoded (up to 3 characters per byte) */
    size_t k = 0;                                    /* file name for the "save as": RFC 5987 encoded */
    for (const char *c = base; *c && k < sizeof fn - 4; c++) {
        unsigned char u = (unsigned char)*c;
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || strchr("-._~", u)) fn[k++] = (char)u;
        else k += snprintf(fn + k, sizeof fn - k, "%%%02X", u);
    }
    fn[k] = 0;
    int hl = snprintf(hdr, sizeof hdr, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                      "Content-Disposition: %s; filename*=UTF-8''%s\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                      (inl && bmp) ? "image/bmp" : "application/octet-stream", (long)st.st_size, inl ? "inline" : "attachment", fn);
    st_set("SENDING", f, 0, (long)st.st_size, 1);
    const int64_t t0 = esp_timer_get_time();
    esp_err_t res = ESP_OK;
    if (httpd_send(r, hdr, hl) != hl) res = ESP_FAIL;
    long done = 0;
    while (res == ESP_OK && !s_stopping) {
        int n = read(fd, s_buf, FBUF);
        if (n <= 0) break;
        for (int o = 0; o < n;) {
            int w = httpd_send(r, (const char *)s_buf + o, n - o);
            if (w == HTTPD_SOCK_ERR_TIMEOUT) continue;
            if (w <= 0) { res = ESP_FAIL; break; }
            o += w;
        }
        done += n;
        st_progress(done);
    }
    close(fd);
    st_set(res == ESP_OK && done == st.st_size ? "SENT" : "FAILED", f, done, (long)st.st_size, 0);
    ESP_LOGI(TAG, "Sent a file (%ld of %ld bytes, %ld KB/s) | internal RAM lowest %u", done, (long)st.st_size,
             (long)(done / ((esp_timer_get_time() - t0) / 1000 + 1)), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    return res;
}

static esp_err_t do_put(httpd_req_t *r)
{
    char f[256], full[300], part[310];
    if (!qarg(r, "f", f, sizeof f) || !path_ok(f) || !strcmp(f, "/")) return send_json_err(r, "400 Bad Request", "Not a valid file name.");
    full_path(full, sizeof full, f);
    snprintf(part, sizeof part, "%s.part", full);
    const long len = (long)r->content_len;
    uint64_t tot = 0, fr = 0;
    esp_vfs_fat_info(ROOT, &tot, &fr);
    if ((uint64_t)len + 256 * 1024 > fr) return send_json_err(r, "507 Insufficient Storage", "The SD card is too full for this file.");
    struct stat st;
    if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) return send_json_err(r, "409 Conflict", "A folder has that name.");
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return send_json_err(r, "500 Internal Server Error", "Could not create the file (is the name allowed on the SD card?).");
    st_set("RECEIVING", f, 0, len, 1);
    const int64_t t0 = esp_timer_get_time();
    long got = 0;
    int fill = 0, tries = 0;
    bool ok = true;
    while (got < len) {
        if (s_stopping) { ok = false; break; }
        int want = FBUF - fill;
        if (want > len - got) want = (int)(len - got);
        int n = httpd_req_recv(r, (char *)s_buf + fill, want);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) { if (++tries < 4) continue; ok = false; break; }
        if (n <= 0) { ok = false; break; }
        tries = 0;
        fill += n; got += n;
        if (fill == FBUF || got == len) {           /* whole sectors from a DMA-capable buffer */
            if (write(fd, s_buf, fill) != fill) { ok = false; break; }
            fill = 0;
            st_progress(got);
        }
    }
    if (close(fd) != 0) ok = false;
    if (ok) {
        unlink(full);                                /* replace an older copy */
        if (rename(part, full) != 0) ok = false;
    }
    if (!ok) unlink(part);
    st_set(ok ? "RECEIVED" : "FAILED", f, got, len, 0);
    const int64_t ms = (esp_timer_get_time() - t0) / 1000;
    ESP_LOGI(TAG, "Received a file: %s, %ld bytes in %lld ms (%ld KB/s)", ok ? "ok" : "FAILED", got, ms,
             ms > 0 ? (long)(got / ms) : 0L);
    if (!ok) return send_json_err(r, "500 Internal Server Error", "The upload was cut off or could not be written.");
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":1}");
}

/* Copy a file (player megiver 2026-12-24: move files between folders). Runs in the transfer task like uploads.
 * f = from, t = to, o = 1 replaces a file already at t. Written as t.part, then renamed. */
static esp_err_t do_copy(httpd_req_t *r)
{
    char f[256], t[256], o[4], full[300], to[300], part[310];
    if (!qarg(r, "f", f, sizeof f) || !path_ok(f) || !qarg(r, "t", t, sizeof t) || !path_ok(t) || !strcmp(t, "/"))
        return send_json_err(r, "400 Bad Request", "Not a valid name.");
    const bool over = qarg(r, "o", o, sizeof o) && o[0] == '1';
    full_path(full, sizeof full, f);
    full_path(to, sizeof to, t);
    struct stat st, st2;
    if (stat(full, &st) != 0) return send_json_err(r, "404 Not Found", "It is not there any more.");
    if (S_ISDIR(st.st_mode)) return send_json_err(r, "400 Bad Request", "Folders cannot be copied, only files (folders can be moved).");
    if (!strcasecmp(full, to)) return send_json_err(r, "409 Conflict", "That is the same file.");
    if (stat(to, &st2) == 0 && (S_ISDIR(st2.st_mode) || !over)) return send_json_err(r, "409 Conflict", "That name is already used there.");
    uint64_t tot = 0, fr = 0;
    esp_vfs_fat_info(ROOT, &tot, &fr);
    if ((uint64_t)st.st_size + 256 * 1024 > fr) return send_json_err(r, "507 Insufficient Storage", "The SD card is too full to copy this file.");
    snprintf(part, sizeof part, "%s.part", to);
    int in = open(full, O_RDONLY);
    if (in < 0) return send_json_err(r, "500 Internal Server Error", "Could not read the file.");
    int out = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) { close(in); return send_json_err(r, "500 Internal Server Error", "Could not create the copy (is the name allowed on the SD card?)."); }
    st_set("COPYING", t, 0, (long)st.st_size, 1);
    const int64_t t0 = esp_timer_get_time();
    long done = 0;
    bool ok = true;
    while (!s_stopping) {
        int n = read(in, s_buf, FBUF);
        if (n < 0) { ok = false; break; }
        if (n == 0) break;
        if (write(out, s_buf, n) != n) { ok = false; break; }
        done += n;
        st_progress(done);
    }
    if (s_stopping || done != (long)st.st_size) ok = false;
    close(in);
    if (close(out) != 0) ok = false;
    if (ok) {
        if (over) unlink(to);
        if (rename(part, to) != 0) ok = false;
    }
    if (!ok) unlink(part);
    st_set(ok ? "COPIED" : "FAILED", t, done, (long)st.st_size, 0);
    const int64_t ms = (esp_timer_get_time() - t0) / 1000;
    ESP_LOGI(TAG, "Copied a file: %s, %ld bytes in %lld ms", ok ? "ok" : "FAILED", done, ms);
    if (!ok) return send_json_err(r, "500 Internal Server Error", "The copy could not be written.");
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":1}");
}

static esp_err_t h_font(httpd_req_t *r)            /* the pixel font for the headings (no access code needed) */
{
    httpd_resp_set_type(r, "font/woff2");
    httpd_resp_set_hdr(r, "Cache-Control", "max-age=86400");
    return httpd_resp_send(r, (const char *)FONT_P2_WOFF2, sizeof FONT_P2_WOFF2);
}

static void worker_task(void *arg)
{
    xfer_job_t j;
    for (;;) {
        if (xQueueReceive(s_jobs, &j, portMAX_DELAY) != pdTRUE) continue;
        if (!j.req) break;                          /* file_server_stop() */
        j.fn(j.req);
        httpd_req_async_handler_complete(j.req);
    }
    for (;;) vTaskSuspend(NULL);                    /* deleted by file_server_stop() */
}
static esp_err_t queue_job(httpd_req_t *r, esp_err_t (*fn)(httpd_req_t *))
{
    if (!authed(r)) return deny(r);                 /* checked here: the request headers are still there */
    httpd_req_t *copy = NULL;
    if (httpd_req_async_handler_begin(r, &copy) != ESP_OK) return send_json_err(r, "500 Internal Server Error", "Busy, please try again.");
    xfer_job_t j = { copy, fn };
    if (xQueueSend(s_jobs, &j, 0) != pdTRUE) {
        httpd_req_async_handler_complete(copy);
        return send_json_err(r, "503 Service Unavailable", "TamaNest is busy with other files. Please try again in a moment.");
    }
    return ESP_OK;
}
static esp_err_t h_get(httpd_req_t *r) { return queue_job(r, do_get); }
static esp_err_t h_put(httpd_req_t *r) { return queue_job(r, do_put); }
static esp_err_t h_copy(httpd_req_t *r) { return queue_job(r, do_copy); }

static esp_err_t h_del(httpd_req_t *r)
{
    if (!authed(r)) return deny(r);
    char f[256], full[300];
    if (!qarg(r, "f", f, sizeof f) || !path_ok(f) || !strcmp(f, "/")) return send_json_err(r, "400 Bad Request", "Not a valid name.");
    full_path(full, sizeof full, f);
    struct stat st;
    if (stat(full, &st) != 0) return send_json_err(r, "404 Not Found", "It is not there any more.");
    if (S_ISDIR(st.st_mode) ? rmdir(full) != 0 : unlink(full) != 0)
        return send_json_err(r, "409 Conflict", S_ISDIR(st.st_mode) ? "Only empty folders can be deleted. Delete what is inside first." : "Could not delete it.");
    st_set("DELETED", f, 0, 0, 0);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":1}");
}

/* Move or rename a file or folder (player megiver 2026-12-24). f = from, t = to (any folder on the card),
 * o = 1 replaces a FILE already at t. A folder never goes into itself. */
static esp_err_t h_move(httpd_req_t *r)
{
    if (!authed(r)) return deny(r);
    char f[256], t[256], o[4], full[300], to[300], tmp[310];
    if (!qarg(r, "f", f, sizeof f) || !path_ok(f) || !strcmp(f, "/") || !qarg(r, "t", t, sizeof t) || !path_ok(t) || !strcmp(t, "/"))
        return send_json_err(r, "400 Bad Request", "Not a valid name.");
    const bool over = qarg(r, "o", o, sizeof o) && o[0] == '1';
    full_path(full, sizeof full, f);
    full_path(to, sizeof to, t);
    const size_t fl = strlen(full);
    if (!strncasecmp(to, full, fl) && to[fl] == '/') return send_json_err(r, "400 Bad Request", "A folder cannot go inside itself.");
    struct stat st, st2;
    if (stat(full, &st) != 0) return send_json_err(r, "404 Not Found", "It is not there any more.");
    if (!strcmp(full, to)) { httpd_resp_set_type(r, "application/json"); return httpd_resp_sendstr(r, "{\"ok\":1}"); }
    const bool same = !strcasecmp(full, to);        /* only upper/lower case changes: the SD card sees one name */
    if (!same && stat(to, &st2) == 0) {
        if (S_ISDIR(st2.st_mode) || S_ISDIR(st.st_mode) || !over) return send_json_err(r, "409 Conflict", "That name is already used there.");
        if (unlink(to) != 0) return send_json_err(r, "500 Internal Server Error", "Could not replace the file that is there.");
    }
    bool ok;
    if (same) {                                     /* via a temporary name */
        snprintf(tmp, sizeof tmp, "%s.mv~", full);
        ok = rename(full, tmp) == 0;
        if (ok && rename(tmp, to) != 0) { rename(tmp, full); ok = false; }
    } else ok = rename(full, to) == 0;
    if (!ok) return send_json_err(r, "500 Internal Server Error", "Could not move it (is the name allowed on the SD card?).");
    const char *fs = strrchr(f, '/'), *ts = strrchr(t, '/');
    const bool ren = (fs - f) == (ts - t) && !strncmp(f, t, (size_t)(fs - f));   /* same folder */
    st_set(ren ? "RENAMED" : "MOVED", t, 0, 0, 0);
    ESP_LOGI(TAG, "%s a %s", ren ? "Renamed" : "Moved", S_ISDIR(st.st_mode) ? "folder" : "file");
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":1}");
}

static esp_err_t h_mkdir(httpd_req_t *r)
{
    if (!authed(r)) return deny(r);
    char d[256], full[300];
    if (!qarg(r, "d", d, sizeof d) || !path_ok(d) || !strcmp(d, "/")) return send_json_err(r, "400 Bad Request", "Not a valid folder name.");
    full_path(full, sizeof full, d);
    if (mkdir(full, 0777) != 0)                     /* (409 only for "already there": folder uploads treat it as fine) */
        return errno == EEXIST ? send_json_err(r, "409 Conflict", "That name is already used.")
                               : send_json_err(r, "500 Internal Server Error", "Could not make the folder.");
    st_set("NEW FOLDER", d, 0, 0, 0);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":1}");
}

/* SCREENSHOTS (owner 2026-12-22): one screenshot for a phone. Only http://<address>/<token>.png answers (a new
 * random token each time, in the QR code); nothing else on the card can be reached. The BMP is sent as a PNG,
 * made row by row while it is sent (png_out.c). */
static char s_sh_path[160], s_sh_uri[24], s_sh_name[72];
typedef struct { httpd_req_t *r; FILE *f; uint8_t *bgr; int w, h, stride; long off; bool up; long sent; } ShareCtx;
static bool sh_row(void *c, int y, uint8_t *rgb)
{
    ShareCtx *x = c;
    const int fy = x->up ? x->h - 1 - y : y;          /* BMP rows usually go bottom-up */
    if (fseek(x->f, x->off + (long)fy * x->stride, SEEK_SET) != 0 || fread(x->bgr, 1, (size_t)x->w * 3, x->f) != (size_t)x->w * 3) return false;
    for (int i = 0; i < x->w; i++) { rgb[3 * i] = x->bgr[3 * i + 2]; rgb[3 * i + 1] = x->bgr[3 * i + 1]; rgb[3 * i + 2] = x->bgr[3 * i]; }
    return !s_stopping;
}
static bool sh_write(void *c, const uint8_t *d, uint32_t n)
{
    ShareCtx *x = c;
    if (httpd_resp_send_chunk(x->r, (const char *)d, (ssize_t)n) != ESP_OK) return false;
    x->sent += (long)n;
    return true;
}
static esp_err_t h_share(httpd_req_t *r)
{
    char u[sizeof s_sh_uri + 8];
    snprintf(u, sizeof u, "%s", r->uri);
    char *q = strchr(u, '?'); if (q) *q = 0;
    if (!s_sh_uri[0] || strcmp(u, s_sh_uri)) {
        httpd_resp_set_status(r, "404 Not Found");
        return httpd_resp_sendstr(r, "Not here. Scan the QR code on TamaNest again.");
    }
    ShareCtx x = { .r = r };
    uint8_t hd[54];
    x.f = fopen(s_sh_path, "rb");
    bool ok = x.f && fread(hd, 1, 54, x.f) == 54 && hd[0] == 'B' && hd[1] == 'M';
    if (ok) {
        #define LE32(o) ((uint32_t)hd[o] | (uint32_t)hd[o + 1] << 8 | (uint32_t)hd[o + 2] << 16 | (uint32_t)hd[o + 3] << 24)
        const int32_t hh = (int32_t)LE32(22);
        x.off = (long)LE32(10); x.w = (int)LE32(18); x.up = hh > 0; x.h = hh > 0 ? hh : -hh;
        ok = hd[28] == 24 && LE32(30) == 0 && x.w > 0 && x.w <= 2048 && x.h > 0 && x.h <= 2048;
        #undef LE32
        x.stride = (x.w * 3 + 3) & ~3;
    }
    if (ok) ok = (x.bgr = malloc((size_t)x.w * 3)) != NULL;
    if (!ok) {
        if (x.f) fclose(x.f);
        st_set("FAILED", s_sh_name, 0, 0, 0);
        httpd_resp_set_status(r, "500 Internal Server Error");
        return httpd_resp_sendstr(r, "TamaNest could not read this screenshot.");
    }
    char cd[120];
    snprintf(cd, sizeof cd, "inline; filename=\"%s\"", s_sh_name);
    httpd_resp_set_type(r, "image/png");
    httpd_resp_set_hdr(r, "Content-Disposition", cd);
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    st_set("SENDING", s_sh_name, 0, 0, 1);
    const int64_t t0 = esp_timer_get_time();
    ok = png_out(x.w, x.h, sh_row, sh_write, &x);
    if (ok) httpd_resp_send_chunk(r, NULL, 0);
    fclose(x.f); free(x.bgr);
    st_set(ok ? "SENT" : "FAILED", s_sh_name, x.sent, x.sent, 0);
    ESP_LOGI(TAG, "Screenshot sent as a PNG: %s (%ld bytes, %lld ms)", ok ? "ok" : "FAILED", x.sent,
             (long long)((esp_timer_get_time() - t0) / 1000));
    return ok ? ESP_OK : ESP_FAIL;
}
esp_err_t file_server_share_start(const char *path, const char *token, const char *name)
{
    if (s_srv) return ESP_ERR_INVALID_STATE;
    memset(&s_st, 0, sizeof s_st);
    snprintf(s_sh_path, sizeof s_sh_path, "%s", path);
    snprintf(s_sh_uri, sizeof s_sh_uri, "/%.12s.png", token);
    snprintf(s_sh_name, sizeof s_sh_name, "%s", name);
    s_stopping = false;
    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.max_open_sockets = 4;
    hc.lru_purge_enable = true;
    hc.stack_size = 8192;                            /* internal: it calls the SD card driver */
    hc.max_uri_handlers = 2;
    hc.recv_wait_timeout = 15;
    hc.send_wait_timeout = 15;
    hc.uri_match_fn = httpd_uri_match_wildcard;
    esp_err_t e = httpd_start(&s_srv, &hc);
    if (e != ESP_OK) { s_srv = NULL; return e; }
    static const httpd_uri_t U = { .uri = "/*", .method = HTTP_GET, .handler = h_share };
    httpd_register_uri_handler(s_srv, &U);
    ESP_LOGI(TAG, "Screenshot sharing on (internal RAM free %u, largest %u)", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    return ESP_OK;
}

esp_err_t file_server_start(const char *code)
{
    if (s_srv) return ESP_OK;
    memset(&s_st, 0, sizeof s_st);
    snprintf(s_code, sizeof s_code, "%s", code);
    if (!s_buf) s_buf = heap_caps_malloc(FBUF, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_buf) return ESP_ERR_NO_MEM;
    s_stopping = false;
    s_jobs = xQueueCreate(4, sizeof(xfer_job_t));  /* made and freed every session (lent memory, see main.c) */
    if (!s_jobs) { heap_caps_free(s_buf); s_buf = NULL; return ESP_ERR_NO_MEM; }
    if (xTaskCreate(worker_task, "file_xfer", 8192, NULL, 5, &s_worker) != pdPASS) {   /* internal stack: SD driver */
        s_worker = NULL; vQueueDelete(s_jobs); s_jobs = NULL; heap_caps_free(s_buf); s_buf = NULL; return ESP_ERR_NO_MEM;
    }
    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.max_open_sockets = 7;                         /* lwIP has 10; httpd keeps 3 for itself */
    hc.lru_purge_enable = true;
    hc.stack_size = 8192;                            /* internal: it calls the SD card driver */
    hc.max_uri_handlers = 10;
    hc.recv_wait_timeout = 15;
    hc.send_wait_timeout = 15;
    esp_err_t e = httpd_start(&s_srv, &hc);
    if (e != ESP_OK) { s_srv = NULL; file_server_stop(); return e; }
    static const httpd_uri_t U[] = {
        { .uri = "/", .method = HTTP_GET, .handler = h_root },
        { .uri = "/api/list", .method = HTTP_GET, .handler = h_list },
        { .uri = "/api/get", .method = HTTP_GET, .handler = h_get },
        { .uri = "/api/put", .method = HTTP_POST, .handler = h_put },
        { .uri = "/api/del", .method = HTTP_POST, .handler = h_del },
        { .uri = "/api/mkdir", .method = HTTP_POST, .handler = h_mkdir },
        { .uri = "/api/move", .method = HTTP_POST, .handler = h_move },
        { .uri = "/api/copy", .method = HTTP_POST, .handler = h_copy },
        { .uri = "/p2.woff2", .method = HTTP_GET, .handler = h_font },
    };
    for (size_t i = 0; i < sizeof U / sizeof U[0]; i++) httpd_register_uri_handler(s_srv, &U[i]);
    ESP_LOGI(TAG, "File server on (internal RAM free %u, largest %u)", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    return ESP_OK;
}

void file_server_stop(void)
{
    s_stopping = true;                               /* a running transfer ends at its next 8 KB */
    if (s_worker) {                                  /* let it finish its request, then park, then delete it */
        xfer_job_t q = { NULL, NULL }, j;
        while (xQueueReceive(s_jobs, &j, 0) == pdTRUE)   /* waiting jobs: give them back to httpd */
            if (j.req) httpd_req_async_handler_complete(j.req);
        xQueueSend(s_jobs, &q, pdMS_TO_TICKS(1000));
        for (int i = 0; i < 300 && eTaskGetState(s_worker) != eSuspended; i++) vTaskDelay(pdMS_TO_TICKS(10));
        vTaskDelete(s_worker);
        s_worker = NULL;
    }
    if (s_srv) { httpd_stop(s_srv); s_srv = NULL; }
    if (s_jobs) { vQueueDelete(s_jobs); s_jobs = NULL; }
    if (s_buf) { heap_caps_free(s_buf); s_buf = NULL; }
    memset(s_code, 0, sizeof s_code);
    s_sh_uri[0] = 0;
    ESP_LOGI(TAG, "File server off");
}
