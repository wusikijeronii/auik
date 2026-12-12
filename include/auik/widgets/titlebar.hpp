#pragma once

#include <acul/point.hpp>
#include <acul/type_traits.hpp>
#include <auik/detail/fwd.hpp>
#include <auik/detail/gpu_context.hpp>
#include <auik/widgets/menu.hpp>
#include "widget.hpp"

#define AUIK_TAG_TITLEBAR                    0xDBECC2C6u
#define AUIK_TAG_TITLEBAR_ICON               0x5A7E4E91u
#define AUIK_TAG_WINDOW_CAPTION_BUTTON       0xEF0A4C09u
#define AUIK_TAG_WINDOW_CAPTION_CLOSE_BUTTON 0x561CF733u
#define AUIK_WINDOW_CAPTION_BTN_MIN          0
#define AUIK_WINDOW_CAPTION_BTN_MAX          1
#define AUIK_WINDOW_CAPTION_BTN_CLOSE        2
#define AUIK_WINDOW_CAPTION_BTN_COUNT        3
#define AUIK_TAG_TITLEBAR_MENU_BAR           0x6541ADB5u
#define AUIK_TAG_TITLEBAR_MENU_ITEM          0xD9F76C8Au
#define AUIK_ICON_CAP_MINIMIZE               0x7CB8CE8Du
#define AUIK_ICON_CAP_MAXIMIZE               0x28392EA5u
#define AUIK_ICON_CAP_RESTORE                0x2F89CAF9u
#define AUIK_ICON_CAP_CLOSE                  0x6D0C422D

namespace auik
{
    class titlebar;

    // flags for window creation, stored as u16 for memory efficiency.
    struct titlebar_create_flags_scope
    {
        enum enum_type : u16
        {
            resizable = 0x0001,     // allows window resizing.
            decorated = 0x0004,     // adds decorations like title bar and borders.
            fullscreen = 0x0008,    // enables fullscreen mode.
            minimize_box = 0x00010, // includes a minimize button.
            maximize_box = 0x00020, // includes a maximize button.
            hidden = 0x00040,       // does not show the window on creation.
            minimized = 0x00080,    // minimized.
            maximized = 0x00100,    // maximized.
            extended_nc_area = 0x00200,
        };
    };

    ACUL_ENUM_FLAGS(titlebar_create_flags);

    struct titlebar_state
    {
        titlebar *titlebar = nullptr;
        titlebar_create_flags flags;
        f32 height = 0.0f;
        i32 padding = 0;
        acul::ipoint32 frame;
        amal::vec2 caption_button_size{};
        bool caption_buttons[AUIK_WINDOW_CAPTION_BTN_COUNT]{};
        image_button *caption_button_widgets[AUIK_WINDOW_CAPTION_BTN_COUNT]{};
        f32 content_end_x = 0.0f;
        f32 caption_buttons_width = 0.0f;
        i32 hover_button = -1;
        i32 active_button = -1;
        void (*destroy)(titlebar_state *state) = nullptr;
    };

    class titlebar final : public widget, public umbf::block
    {
        friend struct titlebar_stream_access;

    public:
        AUIK_EXPORT explicit titlebar(u32 id = AUIK_TAG_TITLEBAR,
                                      struct widget_flags widget_flags = get_default_widget_flags());
        AUIK_EXPORT ~titlebar() override;

        AUIK_EXPORT void set_show_icon(bool value);
        bool show_icon() const { return _show_icon; }
        AUIK_EXPORT void set_menu_popup_viewport(struct viewport *viewport);
        AUIK_EXPORT void add_child(widget *child);
        AUIK_EXPORT void add_children(const acul::vector<class widget *> &children);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        void set_titlebar_state(titlebar_state *state)
        {
            _state = state;
            if (_state) _state->titlebar = this;
        }
        titlebar_state *titlebar_state() const { return _state; }
        AUIK_EXPORT bool reload_caption_button_icons(f32 dpi, const font_registry &fonts);
        AUIK_EXPORT void set_caption_hover_button(i32 index);
        AUIK_EXPORT void set_caption_active_button(i32 index);
        virtual u32 signature() const noexcept override { return AUIK_TAG_TITLEBAR; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        void ensure_icon_widget();
        void ensure_caption_buttons();

        draw_data_id _bg;
        draw_data_id _bg_hit;
        f32 _content_width = 0.0f;
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TITLEBAR};
        style_selector _icon_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TITLEBAR_ICON};
        acul::vector<class widget *> _children;
        image *_icon = nullptr;
        image_button *_caption_buttons[AUIK_WINDOW_CAPTION_BTN_COUNT]{};
        detail::image_texture_resource _icon_texture{};
        f32 _caption_buttons_width = 0.0f;
        struct viewport *_menu_popup_viewport = nullptr;
        bool _show_icon = false;
        struct titlebar_state *_state = nullptr;
    };

    AUIK_EXPORT bool adjust_window_by_titlebar_settings(titlebar *titlebar, titlebar_create_flags flags,
                                                        const font_registry &fonts);

    inline titlebar *make_titlebar(u32 id = AUIK_TAG_TITLEBAR)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<titlebar>(id, widget_flags);
    }

    inline menu_bar *make_titlebar_menubar(u32 id, const acul::vector<string_view> &items = {})
    {
        auto *menu_bar = acul::alloc<class menu_bar>(id, items);
        menu_bar->set_menu_style_tag(AUIK_STYLE_TAG_TITLEBAR_MENU_BAR);
        menu_bar->set_menu_item_style_tag(AUIK_STYLE_TAG_TITLEBAR_MENU_ITEM);
        menu_bar->set_popup_depth_mode(menu_bar::popup_depth_mode::root_overlay);
        return menu_bar;
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream titlebar;
    }
} // namespace auik
