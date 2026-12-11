/* Friends (E9B7AB38) characters: life stage and gender of each character number, as the game's
 * logic uses them (Rurounik's friends_v8_assets.h). TamaNest keeps only this table: no font or
 * character pictures from the ROM are shipped; the link menus are drawn with TamaNest's own font. */
#ifndef TN_FV8_ASSETS_H
#define TN_FV8_ASSETS_H
#include <stdint.h>
#include <stddef.h>
typedef struct { uint8_t stage,gender; } fv8_character;
static const fv8_character fv8_characters[39] = {
    [1]={1,0},
    [2]={1,1},
    [3]={2,0},
    [4]={2,0},
    [5]={2,1},
    [6]={2,1},
    [7]={3,0},
    [8]={3,0},
    [9]={3,0},
    [10]={3,1},
    [11]={3,1},
    [12]={3,1},
    [13]={4,0},
    [14]={4,0},
    [15]={4,0},
    [16]={4,0},
    [17]={4,0},
    [18]={4,0},
    [19]={4,0},
    [20]={4,0},
    [21]={4,0},
    [22]={4,0},
    [23]={4,1},
    [24]={4,1},
    [25]={4,1},
    [26]={4,1},
    [27]={4,1},
    [28]={4,1},
    [29]={4,1},
    [30]={4,1},
    [31]={4,1},
    [32]={4,1},
    [33]={4,1},
    [34]={4,1},
    [35]={4,1},
    [36]={4,1},
    [37]={4,0},
    [38]={4,1},
};
#endif
