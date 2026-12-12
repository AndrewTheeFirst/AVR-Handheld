#ifndef _BLOCKS_H
#define _BLOCKS_H

#include <avr/pgmspace.h>
#include <stdint.h>
#include "color.h"
#include "ssd1306.h"

#define LCD_HEIGHT      s_displayHeight
#define LCD_WIDTH       s_displayWidth

#define TILE_SIZE 16
#define PIECE_SIZE 64

// #define BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(type, orientation) pgm_read_word(&BLOCK_TYPE_AND_ORIENTATION_TO_UINT16_LUT[type - 1][orientation])
#define BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(type, orientation) (BLOCK_TYPE_AND_ORIENTATION_TO_UINT16_LUT[type - 1][orientation])
#define BLOCK_TYPE_TO_RGB_COLOR(type) BLOCK_TYPE_TO_RGB_COLOR_LUT[type - 1]

enum block_type{
    NULL_BLOCK,
    I_BLOCK,
    O_BLOCK,
    T_BLOCK,
    S_BLOCK,
    Z_BLOCK,
    J_BLOCK,
    L_BLOCK,
};

extern const uint16_t BLOCK_TYPE_AND_ORIENTATION_TO_UINT16_LUT[7][4];

extern const struct rgb_color BLOCK_TYPE_TO_RGB_COLOR_LUT[7];

enum adposition{
    UP,
    DOWN,
    LEFT,
    RIGHT,
    AROUND
};

struct game_piece{
    enum block_type type;
    enum adposition orientation;
    int8_t x;
    int8_t y;
};

void ssd1306_fillsquare8(uint16_t x, uint16_t y, uint8_t size);

void draw_tile_absolute(uint16_t x, uint16_t y, struct rgb_color color);

void draw_game_piece_absolute(uint16_t x, uint16_t y, uint16_t block, struct rgb_color color);

void clear_game_piece_absolute(uint16_t x, uint16_t y, uint16_t block, struct rgb_color background);
#endif // _BLOCKS_H