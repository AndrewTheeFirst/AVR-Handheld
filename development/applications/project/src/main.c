#define F_CPU 16000000UL

#include <stdio.h>
#include <avr/io.h>
#include <avr/sleep.h>
#include <avr/interrupt.h>

#include "ssd1306_8bit.h"
#include "blocks.h"

#define TEXT_HEIGHT             8
#define TEXT_WIDTH              6
#define BOARD_PIX_HEIGHT        LCD_HEIGHT
#define BOARD_PIX_WIDTH         160
#define BOARD_PIX_X             80
#define BOARD_PIX_Y             0
#define BOARD_GRID_HEIGHT       15
#define BOARD_GRID_WIDTH        10
#define BOARD_GRID_TOP          0
#define BOARD_GRID_BOTTOM       (BOARD_GRID_HEIGHT - 1)
#define BOARD_GRID_LEFT         0
#define BOARD_GRID_RIGHT        (BOARD_GRID_WIDTH - 1)

#define NEXT_PIECE_BOX_PIX_X    (80 + 160 + 8)
#define NEXT_PIECE_BOX_PIX_Y    (TILE_SIZE * 5)
#define STORED_PIECE_BOX_PIX_X  8
#define STORED_PIECE_BOX_PIX_Y  (TILE_SIZE * 5)

#define INIT_PIECE(piece, _type)    \
    do{                             \
        piece.type = _type;         \
        piece.orientation = 0;      \
        piece.x = 4;                \
        piece.y = - 1;              \
    } while(0)                      \

#define GET_RANDOM_TYPE() ((enum block_type)((rand() % L_BLOCK) + 1))

#define GRID_TO_ABS_X(x) (BOARD_PIX_X + TILE_SIZE * (x))
#define GRID_TO_ABS_Y(y) (BOARD_PIX_Y + TILE_SIZE * (y))

#define BOARD_COL_PRI    RGB8_WHITE
#define BOARD_COL_SEC    RGB8_BLUE_GREY
#define BOARD_COL_TER    RGB8_GREY

#define LCD_RST_PIN             18      // (PC2) Arduino pin numbering 25 -> Library Scheme 18
#define LCD_DC_PIN              17      // (PC1) Arduino pin numbering 24 -> Library Scheme 17
#define LCD_CS_PIN              16      // (PC0) Arduino pin numbering 23 -> Library Scheme 16
#define BUTTON_DDR_MASK         DDRD
#define BUTTON_PIN_MASK         PIND
#define BUTTON_PORT_MASK        PORTD
#define _BUTTON_A_PIN           PIN7
#define _BUTTON_B_PIN           PIN5
#define _BUTTON_C_PIN           PIN6
#define _BUTTON_UP_PIN          PIN3
#define _BUTTON_DOWN_PIN        PIN0
#define _BUTTON_LEFT_PIN        PIN2
#define _BUTTON_RIGHT_PIN       PIN1
#define BUTTON_A_BIT            (1 << _BUTTON_A_PIN)   
#define BUTTON_B_BIT            (1 << _BUTTON_B_PIN)   
#define BUTTON_C_BIT            (1 << _BUTTON_C_PIN)   
#define BUTTON_UP_BIT           (1 << _BUTTON_UP_PIN)   
#define BUTTON_DOWN_BIT         (1 << _BUTTON_DOWN_PIN)   
#define BUTTON_LEFT_BIT         (1 << _BUTTON_LEFT_PIN)   
#define BUTTON_RIGHT_BIT        (1 << _BUTTON_RIGHT_PIN)   
#define BUTTON_A_PRESSED        (!(BUTTON_PIN_MASK & BUTTON_A_BIT))
#define BUTTON_B_PRESSED        (!(BUTTON_PIN_MASK & BUTTON_B_BIT))
#define BUTTON_C_PRESSED        (!(BUTTON_PIN_MASK & BUTTON_C_BIT))
#define BUTTON_UP_PRESSED       (!(BUTTON_PIN_MASK & BUTTON_UP_BIT))
#define BUTTON_DOWN_PRESSED     (!(BUTTON_PIN_MASK & BUTTON_DOWN_BIT))
#define BUTTON_LEFT_PRESSED     (!(BUTTON_PIN_MASK & BUTTON_LEFT_BIT))
#define BUTTON_RIGHT_PRESSED    (!(BUTTON_PIN_MASK & BUTTON_RIGHT_BIT))
#define ALL_BUTTONS             (BUTTON_A_BIT | BUTTON_B_BIT | BUTTON_C_BIT | BUTTON_UP_BIT | BUTTON_DOWN_BIT | BUTTON_LEFT_BIT | BUTTON_RIGHT_BIT)

#define CLEAR_EVENTS()  event_mask = 0
#define SET_EVENT(event) event_mask |= (1 << event)
#define IS_EVENT(event) (event_mask & (1 << event))

// NOTE: If values are not set with care, glitches may occur due to round-to-zero
#define TICK_FREQ           30
#define FALL_RATE_MS        800
#define DEBOUNCE_DELAY_MS   75
#define HOLD_DELAY_MS       400
#define HOLD_TRIG_MS        100

// #define TEST_MODE

enum event{
    EVENT_A_PRESSED     = _BUTTON_A_PIN,
    EVENT_B_PRESSED     = _BUTTON_B_PIN,
    EVENT_C_PRESSED     = _BUTTON_C_PIN,
    EVENT_UP_PRESSED    = _BUTTON_UP_PIN,
    EVENT_DOWN_PRESSED  = _BUTTON_DOWN_PIN,
    EVENT_LEFT_PRESSED  = _BUTTON_LEFT_PIN,
    EVENT_RIGHT_PRESSED = _BUTTON_RIGHT_PIN,
    EVENT_WAKE_UP       = 8
};

enum mcu_state{
    STATE_INIT_MAIN_SCR,
    STATE_IN_MAIN_SCR,
    STATE_IN_GAME
};

// MCU Context

static enum mcu_state current_mcu_state = STATE_INIT_MAIN_SCR;
static inline void set_mcu_state(enum mcu_state state){ current_mcu_state = state; }
static uint8_t previous_buttons;
static volatile uint8_t current_ticks;
static volatile uint16_t event_mask;

enum game_state{
    STATE_GAME_INIT,
    STATE_RUNNING,
    STATE_PAUSED,
    STATE_PENDING_NEXT_PIECE,
    STATE_CLEARING_ROW,
    STATE_SHIFTING_ROW,
    GAME_OVER
};

// TETRIS Context

static enum game_state current_game_state;
static inline void set_game_state(enum game_state state){ current_game_state = state; }
static enum block_type board_buffer[10][15];
static uint8_t fall_rate_in_ticks;
static struct game_piece current_piece;
static int8_t row_found, col_found;
static enum block_type stored_piece_type;
static enum block_type next_piece_type;
static uint16_t current_score;
static bool has_stored;

static uint8_t fall_rate_in_ticks              = FALL_RATE_MS * TICK_FREQ / 1000;
static uint8_t debounce_delay_in_ticks         = DEBOUNCE_DELAY_MS * TICK_FREQ / 1000;
static uint8_t hold_delay_in_ticks             = HOLD_DELAY_MS * TICK_FREQ / 1000;
static uint8_t hold_triggered_delay_in_ticks   = HOLD_TRIG_MS * TICK_FREQ / 1000;

// GRID DRAWING FUNCTIONS

static void draw_tile_grid(int8_t x, int8_t y, struct rgb_color color){
    // return on invalid board tile
    if ((x >= BOARD_GRID_WIDTH) || (y >= BOARD_GRID_HEIGHT) || (x < 0) || (y < 0)){
        return;
    }
    draw_tile_absolute(GRID_TO_ABS_X(x), GRID_TO_ABS_Y(y), color);
}

static void clear_tile_grid(int8_t x, int8_t y){
    // return on invalid board tile
    if ((x >= BOARD_GRID_WIDTH) || (y >= BOARD_GRID_HEIGHT) || (x < 0) || (y < 0)){
        return;
    }
    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_fillsquare8(GRID_TO_ABS_X(x), GRID_TO_ABS_Y(y), TILE_SIZE);
}

static void draw_row_grid(int8_t y){
    if ((y >= BOARD_GRID_HEIGHT) || (y < 0)){
        return;
    }
    for (uint8_t index_x = 0; index_x < BOARD_GRID_WIDTH; index_x++){
        enum block_type type = board_buffer[index_x][y];
        if (type){ // No need to rerender empty square
            draw_tile_grid(index_x, y, BLOCK_TYPE_TO_RGB_COLOR(type));
        }
    }
}

static void clear_row_grid(int8_t y){
    if ((y >= BOARD_GRID_HEIGHT) || (y < 0)){
        return;
    }
    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_fillRect8(
        GRID_TO_ABS_X(0),
        GRID_TO_ABS_Y(y),
        GRID_TO_ABS_X(BOARD_GRID_WIDTH) - 1,
        GRID_TO_ABS_Y(y + 1) - 1
    );
}

static void draw_game_piece_grid(struct game_piece piece){
    if ((piece.x >= BOARD_GRID_WIDTH) || (piece.y >= BOARD_GRID_HEIGHT) || (piece.x < 0) || (piece.y < 0)){
        return;
    }

    // DRAW BLOCK
    draw_game_piece_absolute(
        GRID_TO_ABS_X(piece.x), GRID_TO_ABS_Y(piece.y),
        BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(piece.type, piece.orientation),
        BLOCK_TYPE_TO_RGB_COLOR(piece.type)
    );
}

static void clear_game_piece_grid(struct game_piece piece){
    if ((piece.x >= BOARD_GRID_WIDTH) || (piece.y >= BOARD_GRID_HEIGHT) || (piece.x < 0) || (piece.y < 0)){
        return;
    }

    // CLEAR BLOCK
    clear_game_piece_absolute(
        GRID_TO_ABS_X(piece.x), GRID_TO_ABS_Y(piece.y),
        BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(piece.type, piece.orientation),
        (struct rgb_color)RGB_WHITE
    );
}

static void draw_grid(void){
    for (uint8_t row = 0; row < BOARD_PIX_HEIGHT; row++){ draw_row_grid(row); }
}

static void clear_grid(void){
    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_fillRect8(
        GRID_TO_ABS_X(0),
        GRID_TO_ABS_Y(0),
        GRID_TO_ABS_X(BOARD_GRID_WIDTH) - 1,
        GRID_TO_ABS_Y(BOARD_GRID_HEIGHT) - 1
    );
}

// Written by Asher
static void draw_pause_screen(void)
{
    ssd1306_setRgbColor8(BOARD_COL_SEC);
    ssd1306_fillRect8(88, 72, 231, 167);

    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_drawRect8(92, 76, 227, 163);

    // pause title
    ssd1306_setFixedFont(ssd1306xled_font8x16);
    ssd1306_printFixed8(136, 86, "PAUSED", STYLE_BOLD);

    // button redirects
    ssd1306_setFixedFont(ssd1306xled_font6x8);
    ssd1306_printFixed8(124, 120, "A/C - RESUME", STYLE_NORMAL);
    ssd1306_printFixed8(121, 140, "B - MAIN MENU", STYLE_NORMAL);
}

// Written by Asher
static void clear_pause_screen(void){
    clear_grid();
    draw_grid();
    draw_game_piece_grid(current_piece);
}

// Written by Asher
static void draw_game_over_screen(void){
    
    ssd1306_setRgbColor8(BOARD_COL_SEC);
    ssd1306_fillRect8(88, 64, 231, 175);
    
    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_drawRect8(92, 68, 227, 171);

    ssd1306_setFixedFont(ssd1306xled_font8x16);
    ssd1306_printFixed8(124, 76, "GAME OVER", STYLE_BOLD);

    // final score
    ssd1306_setFixedFont(ssd1306xled_font6x8);
    char score_text[24];
    snprintf(score_text, sizeof(score_text),
             "FINAL SCORE: %u", (unsigned int)current_score);

    ssd1306_printFixed8(112, 104, score_text, STYLE_NORMAL);

    // Button redirects
    ssd1306_printFixed8(127, 128, "A - RESTART", STYLE_NORMAL);
    ssd1306_printFixed8(121, 148, "B - MAIN MENU", STYLE_NORMAL);
}

// GAME FUNCTIONS

static void draw_piece_box(uint8_t x, uint8_t y){
    ssd1306_setRgbColor8(BOARD_COL_TER);
    ssd1306_fillRect8(x, y, x + PIECE_SIZE - 1, y - PIECE_SIZE + 1);
    ssd1306_setRgbColor8(RGB8_BLACK);
    ssd1306_drawRect8(x - 1, y + 1, x + PIECE_SIZE, y - PIECE_SIZE);
}

static void update_score(uint16_t new_score){
    current_score = new_score;
    char score_display_buffer[13];
    // Erase Stale Text
    ssd1306_setRgbColor8(BOARD_COL_SEC);
    ssd1306_fillRect8(0, LCD_HEIGHT - 1, sizeof(score_display_buffer) * TEXT_WIDTH, LCD_HEIGHT - 1 - TEXT_HEIGHT);
    // Write New Text
    ssd1306_setRgbColor8(BOARD_COL_PRI);
    snprintf(score_display_buffer, sizeof(score_display_buffer), "SCORE: %d", new_score);
    ssd1331_printFixed8(0, LCD_HEIGHT - 1 - TEXT_HEIGHT, score_display_buffer, STYLE_NORMAL);
}

static void draw_game_screen(void){
    ssd1306_clearScreen8();

    // Left & Right Bar
    ssd1306_setRgbColor8(BOARD_COL_SEC);
    ssd1306_fillRect8(0, 0, 79, LCD_HEIGHT - 1);
    ssd1306_fillRect8(240, 0, 319, LCD_HEIGHT - 1);

    // Center Column
    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_fillRect8(80, 0, 239, LCD_HEIGHT - 1);
    ssd1306_printFixed8(240 + 32 - 6, 7, "NEXT", STYLE_NORMAL);
    ssd1306_printFixed8(32 - 6, 7, "HOLD", STYLE_NORMAL);
    
    draw_piece_box(NEXT_PIECE_BOX_PIX_X, NEXT_PIECE_BOX_PIX_Y);
    draw_piece_box(STORED_PIECE_BOX_PIX_X, STORED_PIECE_BOX_PIX_Y);
    update_score(0);
}

// Set current piece to next piece. Generate and render random next piece.
static void get_next_piece(void){
    INIT_PIECE(current_piece, next_piece_type);
    clear_game_piece_absolute(
        NEXT_PIECE_BOX_PIX_X + 16,
        NEXT_PIECE_BOX_PIX_Y - 16 + 1,
        BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(next_piece_type, 0),
        (struct rgb_color)RGB_GREY
    );
    next_piece_type = GET_RANDOM_TYPE();
    draw_game_piece_absolute(
        NEXT_PIECE_BOX_PIX_X + 16,
        NEXT_PIECE_BOX_PIX_Y - 16 + 1,
        BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(next_piece_type, 0),
        BLOCK_TYPE_TO_RGB_COLOR(next_piece_type)
    );
}

static void init_tetris(void){
    fall_rate_in_ticks = FALL_RATE_MS * TICK_FREQ / 1000;
    srand(TCNT1); // Use timer count as a seed
    // Clear Board Buffer
    for (uint8_t index_x = 0; index_x < BOARD_GRID_WIDTH; index_x++){
        memset(board_buffer[index_x], NULL_BLOCK, sizeof(enum block_type) * BOARD_GRID_HEIGHT);
    }
    stored_piece_type = NULL_BLOCK;
    current_piece.type = NULL_BLOCK;
    next_piece_type = GET_RANDOM_TYPE();
    has_stored = false;
    row_found = 0;
    col_found = 0;
    draw_game_screen();
    get_next_piece();
    set_game_state(STATE_RUNNING);
}

// Adds current piece to board buffer
static void update_board_buffer(void){
    uint16_t block = BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(current_piece.type, current_piece.orientation);
    for (uint8_t index_x = 0; index_x < 4; index_x++){
        for (uint8_t index_y = 0; index_y < 4; index_y++){
            uint8_t bit = index_x + index_y * 4;
            if (block & ((uint16_t)1 << bit)){
                uint8_t board_x = current_piece.x + (3 - index_x);
                uint8_t board_y = current_piece.y - index_y;
                if (board_x < BOARD_GRID_WIDTH && board_y < BOARD_GRID_HEIGHT){
                    board_buffer[board_x][board_y] = current_piece.type;
                }
            }
        }
    }
}

static bool piece_can_move(enum adposition direction){
    if (direction == DOWN && current_piece.y == BOARD_GRID_BOTTOM){
        return false;
    }
    if (direction == LEFT && current_piece.x == BOARD_GRID_LEFT){
        return false;
    }
    uint16_t block;
    uint8_t orientation = current_piece.orientation;
    int8_t check_offset_x = 0, check_offset_y = 0;
    switch(direction){
        case LEFT:
            check_offset_x = -1;
            break;
        case RIGHT:
            check_offset_x = 1;
            break;
        case DOWN:
            check_offset_y = 1;
            break;
        case AROUND:
            orientation = (current_piece.orientation + 1) % 4;
            break;
    }
    block = BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(current_piece.type, orientation);
    for (uint8_t index_x = 0; index_x < 4; index_x++){
        for (uint8_t index_y = 0; index_y < 4; index_y++){
            uint8_t bit = index_x + index_y * 4;
            if (block & ((uint16_t)1 << bit)){ // found current_piece tile
                uint8_t board_x = current_piece.x + (3 - index_x);
                uint8_t board_y = current_piece.y - index_y;
                // check if another tile already at location  
                int8_t checking_x = board_x + check_offset_x;
                int8_t checking_y = board_y + check_offset_y;
                if ((checking_x < 0) || (checking_x > BOARD_GRID_WIDTH - 1) || (checking_y > BOARD_GRID_HEIGHT - 1)){ // Off grid
                    return false;
                }
                else if (checking_y < 0){ continue; } // Checking above board
                else if (board_buffer[checking_x][checking_y] != 0){ return false; } // Piece @ Tile
            }
        }
    }
    return true;
}

// Determines the symmetric difference between frames to render only whats necessary. 
static void update_and_render_piece_position(enum adposition direction){
    struct rgb_color color = BLOCK_TYPE_TO_RGB_COLOR(current_piece.type);
    uint16_t b2, b1 = BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(current_piece.type, current_piece.orientation);
    switch(direction){
        case UP:
            break;
        case DOWN:
            b2 = (b1 >> 4); // Shift Down
            clear_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x), GRID_TO_ABS_Y(current_piece.y),
                b1 & ~b2, // Blocks to clear
                (struct rgb_color)RGB_WHITE
            );
            b2 = (b1 << 4); // Shift Up
            draw_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x), GRID_TO_ABS_Y(current_piece.y + 1), // Virtual Shift Down
                b1 & ~b2, // Blocks to redraw
                color
            );
            current_piece.y += 1; // Update Position
            break;
        case LEFT:
            b2 =    ((b1 & 0xF000) << 1) |
                    ((b1 & 0x0F00) << 1) |
                    ((b1 & 0x00F0) << 1) |
                    ((b1 & 0x000F) << 1); // Shift Left
            clear_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x), GRID_TO_ABS_Y(current_piece.y),
                b1 & ~b2, // blocks to clear
                (struct rgb_color)RGB_WHITE
            );
            b2 =    ((b1 & 0xF000) >> 1) |
                    ((b1 & 0x0F00) >> 1) |
                    ((b1 & 0x00F0) >> 1) |
                    ((b1 & 0x000F) >> 1); // Shift Right
            draw_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x - 1), GRID_TO_ABS_Y(current_piece.y),
                b1 & ~b2, // blocks to redraw
                color
            );
            current_piece.x -= 1;
            break;
        case RIGHT:
            b2 =    ((b1 & 0xF000) >> 1) |
                    ((b1 & 0x0F00) >> 1) |
                    ((b1 & 0x00F0) >> 1) |
                    ((b1 & 0x000F) >> 1); // Shift Right
            clear_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x), GRID_TO_ABS_Y(current_piece.y),
                b1 & ~b2, // blocks to clear
                (struct rgb_color)RGB_WHITE
            );
            b2 =    ((b1 & 0xF000) << 1) |
                    ((b1 & 0x0F00) << 1) |
                    ((b1 & 0x00F0) << 1) |
                    ((b1 & 0x000F) << 1); // Shift Left
            draw_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x + 1), GRID_TO_ABS_Y(current_piece.y),
                b1 & ~b2, // blocks to redraw
                color
            );
            current_piece.x += 1;
            break;
        case AROUND:
            b2 = BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(current_piece.type, (current_piece.orientation + 1) % 4); // Rotate (Desired Position)
            clear_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x), GRID_TO_ABS_Y(current_piece.y),
                b1 & ~b2, // blocks to clear
                (struct rgb_color)RGB_WHITE
            );
            draw_game_piece_absolute(
                GRID_TO_ABS_X(current_piece.x), GRID_TO_ABS_Y(current_piece.y),
                b2 & ~b1, // blocks to redraw
                color
            );
            current_piece.orientation = (current_piece.orientation + 1) % 4; // Update Position
            break;
    }
}

// Returns the row number of the highest full row. Returns -1 if no full row exists.
static int scan_board_for_full_row(void){
    row_found = -1;
    for (uint8_t index_y = 0; index_y < BOARD_GRID_HEIGHT; index_y++){
        for (uint8_t index_x = 0; index_x < BOARD_GRID_WIDTH; index_x++){
            if (board_buffer[index_x][index_y] == 0){ // Cant be a full row
                break;
            }
            if (index_x == BOARD_GRID_WIDTH - 1){ // Found a full row
                row_found = index_y;
                return row_found;
            }
        }
    }
    return row_found;
}

// Clear the current row, and shift blocks down. Re-render changes.
static void shift_row_down(uint8_t row){
    clear_row_grid(row);
    bool requires_render = false;
    for (uint8_t index_x = 0; index_x < BOARD_GRID_WIDTH; index_x++){
        enum block_type block_above = board_buffer[index_x][row];
        if (block_above){
            requires_render = true;
        }
        board_buffer[index_x][row + 1] = board_buffer[index_x][row];
        board_buffer[index_x][row] = 0; 
    }
    if (requires_render){
        draw_row_grid(row + 1);
    }
}

static void attempt_clear_row_start(void){
    scan_board_for_full_row();
    if (row_found >= 0){
        col_found = 0;
        update_score(current_score + 1);
        set_game_state(STATE_CLEARING_ROW);
    }
    else{
        set_game_state(STATE_PENDING_NEXT_PIECE);
    }
}

static void store_current_piece(void){
    has_stored = true;
    clear_game_piece_grid(current_piece);
    if (stored_piece_type == NULL_BLOCK){ // Store Current Piece
        stored_piece_type = current_piece.type;
        set_game_state(STATE_PENDING_NEXT_PIECE);
    }
    else{ // Swap Current Piece for Stored
        enum block_type temp_type = stored_piece_type;
        clear_game_piece_absolute(
            STORED_PIECE_BOX_PIX_X + 16,
            STORED_PIECE_BOX_PIX_Y - 16 + 1,
            BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(stored_piece_type, 0),
            (struct rgb_color)RGB_GREY
        );
        stored_piece_type = current_piece.type;
        INIT_PIECE(current_piece, temp_type);
    }
    draw_game_piece_absolute(
        STORED_PIECE_BOX_PIX_X + TILE_SIZE,
        STORED_PIECE_BOX_PIX_Y - TILE_SIZE + 1,
        BLOCK_TYPE_AND_ORIENTATION_TO_UINT16(stored_piece_type, 0),
        BLOCK_TYPE_TO_RGB_COLOR(stored_piece_type)
    );
}

static void handle_running_state(void){

    if (current_ticks >= fall_rate_in_ticks){ // Time to move piece down
        if (piece_can_move(DOWN)){
            update_and_render_piece_position(DOWN);
        }
        else{ // Piece has landed
            update_board: update_board_buffer();
            has_stored = false;
            if (current_piece.y == BOARD_GRID_TOP){
                draw_game_over_screen();
                set_game_state(GAME_OVER);
            }
            else{
                attempt_clear_row_start();
            }
        }
        current_ticks = 0;
    }
    else if ((BUTTON_PIN_MASK & ALL_BUTTONS) != ALL_BUTTONS){
        if (IS_EVENT(EVENT_C_PRESSED)){
            draw_pause_screen();
            set_game_state(STATE_PAUSED);
        }
        else if (IS_EVENT(EVENT_LEFT_PRESSED) && piece_can_move(LEFT)){
            update_and_render_piece_position(LEFT);
        }
        else if (IS_EVENT(EVENT_RIGHT_PRESSED) && piece_can_move(RIGHT)){
            update_and_render_piece_position(RIGHT);
        }
        else if (IS_EVENT(EVENT_DOWN_PRESSED) && piece_can_move(DOWN)){
            update_and_render_piece_position(DOWN);
        }
        else if (IS_EVENT(EVENT_A_PRESSED) && piece_can_move(AROUND)){
            update_and_render_piece_position(AROUND);
        }
        else if IS_EVENT(EVENT_B_PRESSED){
            while(piece_can_move(DOWN)){ update_and_render_piece_position(DOWN); } 
            goto update_board;
        }
        else if(IS_EVENT(EVENT_UP_PRESSED) && !has_stored){
            store_current_piece();
        }
    }
}

// Written by Asher
static void handle_paused_state(void){
    if (IS_EVENT(EVENT_A_PRESSED) || IS_EVENT(EVENT_C_PRESSED)){
        clear_pause_screen();
        current_ticks = 0;
        set_game_state(STATE_RUNNING);
    }
    else if (IS_EVENT(EVENT_B_PRESSED)){
        set_mcu_state(STATE_INIT_MAIN_SCR);
    }
}

static void handle_pending_next_piece_state(void){
    get_next_piece();
    uint8_t is_blocked = !piece_can_move(DOWN);
    current_piece.y++;
    draw_game_piece_grid(current_piece);
    if (is_blocked){ 
        draw_game_over_screen();
        set_game_state(GAME_OVER); }
    else{ set_game_state(STATE_RUNNING); }
}

static void handle_clearing_row_state(void){
    clear_tile_grid(col_found, row_found);
    board_buffer[col_found][row_found] = 0;
    if (col_found++ == BOARD_GRID_RIGHT){
        set_game_state(STATE_SHIFTING_ROW);
        row_found--;
    }
}

static void handle_shifting_row_state(void){
    shift_row_down(row_found);
    if (row_found-- == BOARD_GRID_TOP){
        attempt_clear_row_start();
    }
}

// Written by Asher
static void handle_game_over_state(void){
    if (IS_EVENT(EVENT_A_PRESSED)){
        current_ticks = 0;
        set_game_state(STATE_GAME_INIT);
    }
    else if (IS_EVENT(EVENT_B_PRESSED)){
        set_mcu_state(STATE_INIT_MAIN_SCR);
    }
}

static void tetris_main(void){
    switch(current_game_state){
        case STATE_GAME_INIT:
            init_tetris();
            break;
        case STATE_RUNNING:
            handle_running_state();
            break;
        case STATE_PAUSED:
            handle_paused_state();
            break;
        case STATE_PENDING_NEXT_PIECE:
            handle_pending_next_piece_state();
            break;
        case STATE_CLEARING_ROW:
            handle_clearing_row_state();
            break;
        case STATE_SHIFTING_ROW:
            handle_shifting_row_state();
            break;
        case GAME_OVER:
            handle_game_over_state();
            break;
        default:
            break;
    }

}


// MENU DRAWING FUNCTIONS
// Written by Asher

static void draw_tetris_title(void){
    const char *title = "TETRIS";

    const uint8_t colors[6][3] = {
        { RGB8_PRIMARY_RED },
        { RGB8_BLUE_GREY },
        { RGB8_GREY },
        { RGB8_PRIMARY_RED },
        { RGB8_BLUE_GREY },
        { RGB8_GREY }
    };

    ssd1306_setFixedFont(ssd1306xled_font8x16);

    for (uint8_t i = 0; i < 6; i++)
    {
        uint16_t x = 42U + i * 40U;
        char letter[2] = { title[i], '\0' };

        ssd1306_setRgbColor8(
            colors[i][0], colors[i][1], colors[i][2]
        );
        ssd1306_fillsquare8(x, 40, 36);

        ssd1306_setRgbColor8(BOARD_COL_PRI);
        ssd1306_printFixed8(
            x + 14, 50, letter, STYLE_NORMAL
        );
    }

    // Restore the small font for prompts and gameplay
    ssd1306_setFixedFont(ssd1306xled_font6x8);
}

// Written by Asher
static void draw_menu(void)
{
    ssd1306_clearScreen8();
   
    draw_tetris_title();

    ssd1306_setRgbColor8(BOARD_COL_PRI);
    ssd1306_printFixed8( 112, 120, "PRESS A TO START", STYLE_BOLD);
}

// Written by Asher
static void handle_init_main_scr_state(void){
    draw_menu();
    set_mcu_state(STATE_IN_MAIN_SCR);
}

// Written by Asher
static void handle_in_main_scr_state(void){
    // Blink the start prompt
    if (current_ticks % 24 < 12)
        ssd1306_setRgbColor8(RGB8_WHITE);
    else
        ssd1306_setRgbColor8(RGB8_BLACK);

    ssd1306_printFixed8(
        112, 120, "PRESS A TO START", STYLE_BOLD
    );

    // Start a new game when A is pressed
    if (IS_EVENT(EVENT_A_PRESSED))
    {
        current_ticks = 0;
        set_game_state(STATE_GAME_INIT);
        set_mcu_state(STATE_IN_GAME);
    }
}

static void init_lcd(void){
    // Initialize ILI9341 over SPI
    ili9341_240x320_spi_init(LCD_RST_PIN, LCD_CS_PIN, LCD_DC_PIN);
    // ILI9341 drawing API works in normal RGB mode
    ssd1306_setMode(LCD_MODE_NORMAL);
    ili9341_setRotation(1);
    ssd1306_clearScreen8();
    ssd1306_setFixedFont(ssd1306xled_font6x8);
}

static void start_ticks(void){
    TIMSK1  = (1 << OCIE1A);                            // Enable Compare Match Interrupt
    OCR1A   = F_CPU / 64 / TICK_FREQ - 1;               // Set OCR1A for target TICK_FREQ
    TCCR1B  = (1 << CS11) | (1 << CS10) | (1 << WGM12); // CLK_DIV=64, MODE=CTC
}

// Written by Asher
static void init_buttons(void){
    BUTTON_DDR_MASK &= ~ALL_BUTTONS;    // Configure pins as inputs
    BUTTON_PORT_MASK |= ALL_BUTTONS;    // Enable internal pull-up resistors
    previous_buttons = BUTTON_PIN_MASK & ALL_BUTTONS;
}

int main(void){
    sei();
    init_lcd();
    init_buttons();
    set_sleep_mode(SLEEP_MODE_IDLE);
    start_ticks();
    SET_EVENT(EVENT_WAKE_UP);
#ifdef TEST_MODE
    DDRB |= (1 << DDB1); TCCR1A  = (1 << COM1A0); DDRC |= (1 << DDC4);
#endif
    // MAIN LOOP
    while(1){
        if (!IS_EVENT(EVENT_WAKE_UP)){
            sleep_mode();
            continue;
        }
        switch(current_mcu_state){
            case STATE_INIT_MAIN_SCR:
                handle_init_main_scr_state(); // added to main by Asher
                break;
            case STATE_IN_MAIN_SCR:
                handle_in_main_scr_state(); // added to main by Asher
                break;
            case STATE_IN_GAME:
#ifdef TEST_MODE
                if (current_game_state == STATE_RUNNING){ PORTC |= (1 << PORTC4); }
#endif
                tetris_main();
#ifdef TEST_MODE
                if (current_game_state == STATE_RUNNING){ PORTC &= ~(1 << PORTC4); }
#endif
                break;
        }
        CLEAR_EVENTS();
    }
}

static int8_t button_accu[8] = { 0 };

static void update_button_status(uint8_t button_pin, bool is_pressed){
    if (!is_pressed){
        button_accu[button_pin] = 0;
    }
    else if (is_pressed && button_accu[button_pin] < 0){
        button_accu[button_pin] -= 1;
    }
    else{
        button_accu[button_pin] += 1;
    }
    
    if (button_accu[button_pin] >= debounce_delay_in_ticks){
        button_accu[button_pin] = -1;
        SET_EVENT(button_pin);
    }
    else if(button_accu[button_pin] <= -hold_delay_in_ticks){
        button_accu[button_pin] = -hold_delay_in_ticks + hold_triggered_delay_in_ticks;
        SET_EVENT(button_pin);
    }
}

ISR(TIMER1_COMPA_vect){
    SET_EVENT(EVENT_WAKE_UP);
    current_ticks++;
    update_button_status(_BUTTON_A_PIN, BUTTON_A_PRESSED);
    update_button_status(_BUTTON_B_PIN, BUTTON_B_PRESSED);
    update_button_status(_BUTTON_C_PIN, BUTTON_C_PRESSED);
    update_button_status(_BUTTON_UP_PIN, BUTTON_UP_PRESSED);
    update_button_status(_BUTTON_DOWN_PIN, BUTTON_DOWN_PRESSED);
    update_button_status(_BUTTON_LEFT_PIN, BUTTON_LEFT_PRESSED);
    update_button_status(_BUTTON_RIGHT_PIN, BUTTON_RIGHT_PRESSED);
}