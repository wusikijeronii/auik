#pragma once

#include "../theme.hpp"
#include "text.hpp"
#include "widget.hpp"

#define AUIK_TAG_TEXT_BUTTON 0x6544FF93u

namespace auik
{
    class AUIK_CLASS_EXPORT text_button : public widget, public umbf::block
    {
    public:
        text_button(u32 id, string_view text, amal::vec2 inline_size, struct widget_flags widget_flags,
                    struct event_flags event_flags, u32 style_tag_id)
            : widget(id, widget_flags, event_flags, {{0.0f, 0.0f}, inline_size}, style_tag_id),
              _style({theme::STYLE_ID_INVALID, style_tag_id}),
              _text(acul::alloc<class text>(AUIK_TAG_TEXT, text, amal::vec2{0.0f, 0.0f}, widget_flags::visible,
                                            default_text_layout_flags()))
        {
            _text->set_parent(this);
            _text->set_style_tag(AUIK_STYLE_TAG_NO_PAD);
        }
        ~text_button() override { acul::release(_text); }

        AUIK_EXPORT style_update_flags update_style() override;
        bool update_locale() override { return _text && _text->update_locale(); }
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;

        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_TEXT_BUTTON; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

        const acul::string &str() const { return _text->str(); }
        void set_text(const acul::string &text) { _text->set_text(text); }
        void set_text(string_view text) { _text->set_text(text); }
        void set_model_binding(struct model_binding *binding) { _text->set_model_binding(binding); }
        bool translated_text() const { return _text && _text->translated_text(); }
        const char *translated_text_literal() const { return _text ? _text->translated_text_literal() : nullptr; }
        u32 style_tag() const { return _style.tag_id; }
        void set_style_tag(u32 tag_id)
        {
            if (_style.tag_id == tag_id) return;
            _style = {theme::STYLE_ID_INVALID, tag_id};
            set_rect_tag_id(tag_id);
        }

    private:
        draw_data_id _bg;
        style_selector _style;
        text *_text = nullptr;
        u32 _resolved_text_color{0};
        bool _text_draw_dirty = true;
    };

    inline text_button *make_text_button(u32 id, string_view text = "", amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<text_button>(id, text, inline_size, widget_flags, event_flags::none,
                                        AUIK_STYLE_TAG_TEXT_BUTTON);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream text_button;
    }
} // namespace auik
