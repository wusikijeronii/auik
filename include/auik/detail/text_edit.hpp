#pragma once

// text-editing interface adapted from stb_textedit.h via dear im_gui's
// imstb_textedit.h. the implementation has been reworked for AUIK.

#include <acul/scalars.hpp>
#include <acul/vector.hpp>

#define AUIK_TEXT_EDIT_UNDO_STATE_COUNT 99
#define AUIK_TEXT_EDIT_UNDO_CHAR_COUNT  999
#define AUIK_TEXT_EDIT_KEY_LEFT         0x200000
#define AUIK_TEXT_EDIT_KEY_RIGHT        0x200001
#define AUIK_TEXT_EDIT_KEY_UP           0x200002
#define AUIK_TEXT_EDIT_KEY_DOWN         0x200003
#define AUIK_TEXT_EDIT_KEY_LINE_START   0x200004
#define AUIK_TEXT_EDIT_KEY_LINE_END     0x200005
#define AUIK_TEXT_EDIT_KEY_TEXT_START   0x200006
#define AUIK_TEXT_EDIT_KEY_TEXT_END     0x200007
#define AUIK_TEXT_EDIT_KEY_DELETE       0x200008
#define AUIK_TEXT_EDIT_KEY_BACKSPACE    0x200009
#define AUIK_TEXT_EDIT_KEY_UNDO         0x20000A
#define AUIK_TEXT_EDIT_KEY_REDO         0x20000B
#define AUIK_TEXT_EDIT_KEY_WORD_LEFT    0x20000C
#define AUIK_TEXT_EDIT_KEY_WORD_RIGHT   0x20000D
#define AUIK_TEXT_EDIT_KEY_PAGE_UP      0x20000E
#define AUIK_TEXT_EDIT_KEY_PAGE_DOWN    0x20000F
#define AUIK_TEXT_EDIT_KEY_SHIFT        0x400000

namespace auik::detail
{
    struct text_edit_undo_record
    {
        int where = 0;
        int insert_length = 0;
        int delete_length = 0;
        int char_storage = 0;
    };

    struct text_edit_undo_state
    {
        text_edit_undo_record undo_rec[AUIK_TEXT_EDIT_UNDO_STATE_COUNT]{};
        int undo_char[AUIK_TEXT_EDIT_UNDO_CHAR_COUNT]{};
        short undo_point = 0;
        short redo_point = 0;
        int undo_char_point = 0;
        int redo_char_point = 0;
    };

    struct text_edit_row
    {
        f32 x0 = 0.0f;
        f32 x1 = 0.0f;
        f32 baseline_y_delta = 0.0f;
        f32 ymin = 0.0f;
        f32 ymax = 0.0f;
        int num_chars = 0;
    };

    struct text_edit_cursor
    {
        int cursor = 0;
        int select_start = 0;
        int select_end = 0;
        unsigned char has_preferred_x = 0;
        unsigned char cursor_at_end_of_line = 0;
        f32 preferred_x = 0.0f;

        bool has_selection() const { return select_start != select_end; }
    };

    struct text_edit_state
    {
        acul::vector<text_edit_cursor> cursors;
        text_edit_undo_state undostate{};
        unsigned char insert_mode = 0;
        unsigned char single_line = 0;
        int row_count_per_page = 0;

        bool has_selection() const;
        void clear_cursors();
        text_edit_cursor &primary_cursor();
        const text_edit_cursor &primary_cursor() const;
    };

    struct text_edit_string
    {
        void *user_data = nullptr;

        int (*string_len)(void *user_data) = nullptr;
        void (*layout_row)(text_edit_row *row, void *user_data, int line_start_idx) = nullptr;
        f32 (*get_width)(void *user_data, int line_start_idx, int char_idx) = nullptr;
        int (*get_char)(void *user_data, int char_idx) = nullptr;
        bool (*insert_chars)(void *user_data, int pos, const int *text, int text_len) = nullptr;
        void (*delete_chars)(void *user_data, int pos, int count) = nullptr;
        bool (*replace_chars)(void *user_data, int pos, int delete_count, const int *text, int text_len) = nullptr;
        int (*key_to_text)(int key) = nullptr;
        bool (*is_space)(int ch) = nullptr;
        int (*next_char_index)(void *user_data, int idx) = nullptr;
        int (*prev_char_index)(void *user_data, int idx) = nullptr;
    };

    void text_edit_initialize_state(text_edit_state *state, bool is_single_line);
    void text_edit_click(text_edit_string *str, text_edit_state *state, f32 x, f32 y);
    void text_edit_drag(text_edit_string *str, text_edit_state *state, f32 x, f32 y);
    bool text_edit_cut(text_edit_string *str, text_edit_state *state);
    bool text_edit_paste(text_edit_string *str, text_edit_state *state, const int *text, int text_len);
    void text_edit_key(text_edit_string *str, text_edit_state *state, int key);
    void text_edit_text(text_edit_string *str, text_edit_state *state, const int *text, int text_len);
} // namespace auik::detail
