#include "ssd1306_8bit.h"
#include "blocks.h"
#include "color.h"
#include <stdint.h>

const uint16_t BLOCK_TYPE_AND_ORIENTATION_TO_UINT16_LUT[7][4] = {
    // I_BLOCK (2)
    {
        0X8888,
        0X000F,
        0X8888,
        0X000F
    },

    // O_BLOCK (1)
    {
        0X00CC,
        0X00CC,
        0X00CC,
        0X00CC
    },

    // T_BLOCK (4)
    {
        0X00E4,
        0X08C8,
        0X004E,
        0X04C4
    },

    // S_BLOCK (2)
    {
        0X006C,
        0X08C4,
        0X006C,
        0X08C4
    },

    // Z_BLOCK (2)
    {
        0x00C6,
        0x04C8,
        0x00C6,
        0x04C8
    },

    // J_BLOCK (4)
    {
        0x044C,
        0x008E,
        0x0C88,
        0x00E2
    },

    // L_BLOCK (4)
    {
        0x088C,
        0x00E8,
        0x0C44,
        0x002E
    }
};

const struct rgb_color BLOCK_TYPE_TO_RGB_COLOR_LUT[7] = {
    RGB_LIGHT_BLUE,
    RGB_YELLOW,
    RGB_PURPLE,
    RGB_GREEN,
    RGB_RED,
    RGB_DARK_BLUE,
    RGB_ORANGE
};

void ssd1306_fillsquare8(uint16_t x, uint16_t y, uint8_t size){
    if ((x > (LCD_WIDTH - size)) ||
        (y > (LCD_HEIGHT - size))){
            // SDL_Log("<SQUARE FILL ERROR: OUT OF RANGE> x=%d y=%d\n", x, y);
            return;
    }
    ssd1306_fillRect8(x, y, x + size - 1, y + size - 1);
}

void draw_tile_absolute(uint16_t x, uint16_t y, struct rgb_color color){
    // Draw Outline
    if ((x > (LCD_WIDTH - TILE_SIZE)) ||
        (y > (LCD_HEIGHT - TILE_SIZE))){
            // SDL_Log("<TILE DRAW ERROR: OUT OF RANGE> y=%d\n", y);
            return;
    }
    ssd1306_setRgbColor8(RGB8_BLACK);
    for (uint8_t i = 0; i < 4; i++){
        ssd1306_drawRect8(x + i, y + i, x + 15 - i, y + 15 - i);
    }
    // Draw Primary Fill
    ssd1306_setRgbColor8(color.r, color.g, color.b);
    ssd1306_fillsquare8(x + 8, y + 4, 4);
    ssd1306_fillsquare8(x + 4, y + 8, 4);
    ssd1306_fillsquare8(x + 8, y + 8, 4);

    // Draw Highlight
    ssd1306_setRgbColor8(RGB8_WHITE);
    ssd1306_fillsquare8(x + 4, y + 4, 4);
}

void draw_game_piece_absolute(uint16_t x, uint16_t y, uint16_t block, struct rgb_color color){
    // DRAW BLOCK TILES
    for (uint8_t index_x = 0; index_x < 4; index_x++){
        for (uint8_t index_y = 0; index_y < 4; index_y++){
            uint8_t bit = index_x + index_y * 4;
            if (block & ((uint16_t)1 << bit)){
                draw_tile_absolute(
                    x + TILE_SIZE * (3 - index_x),
                    y - TILE_SIZE * (index_y),
                    color
                );
            }
        }
    }
}

void clear_game_piece_absolute(uint16_t x, uint16_t y, uint16_t block, struct rgb_color background){
    ssd1306_setRgbColor8(background.r, background.g, background.b);
    for (uint8_t index_x = 0; index_x < 4; index_x++){
        for (uint8_t index_y = 0; index_y < 4; index_y++){
            uint8_t bit = index_x + index_y * 4;
            if (block & ((uint16_t)1 << bit)){
                ssd1306_fillsquare8(
                    x + TILE_SIZE * (3 - index_x),
                    y - TILE_SIZE * (index_y),
                    16
                );
            }
        }
    }
}
