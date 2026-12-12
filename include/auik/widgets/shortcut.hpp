#pragma once

#include "containers.hpp"
#include "text.hpp"

#define AUIK_TAG_SHORTCUT 0x33B5B50Eu
#define AUIK_TAG_SHORTCUT_INPUT 0x0C5D43AEu

namespace auik
{
    class shortcut_label final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit shortcut_label(u32 id, const acul::vector<string_view> &parts = {});
        AUIK_EXPORT ~shortcut_label() override;

        AUIK_EXPORT void set_parts(const acul::vector<string_view> &parts);
        AUIK_EXPORT acul::vector<acul::string> parts() const;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        u32 signature() const noexcept override { return AUIK_TAG_SHORTCUT; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        void clear_parts();

        acul::vector<text *> _parts;
        acul::vector<detail::rect_data> _key_rects;
        acul::vector<draw_data_id> _key_draw_ids;
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SHORTCUT};
        style_selector _key_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SHORTCUT_KEY};
    };

    inline shortcut_label *make_shortcut_label(u32 id, const acul::vector<string_view> &parts = {})
    {
        return acul::alloc<shortcut_label>(id, parts);
    }

    class shortcut_input final : public draw_block
    {
    public:
        AUIK_EXPORT explicit shortcut_input(u32 id, const acul::vector<string_view> &parts = {});

        AUIK_EXPORT void set_parts(const acul::vector<string_view> &parts);
        AUIK_EXPORT void set_capturing(bool value);
        shortcut_label *label() const { return _label; }
        u32 signature() const noexcept override { return AUIK_TAG_SHORTCUT_INPUT; }
        umbf::block *as_snapshot_block() noexcept override { return nullptr; }

    private:
        shortcut_label *_label = nullptr;
        text *_caret = nullptr;
        bool _capturing = true;
        bool _empty = true;
    };

    inline shortcut_input *make_shortcut_input(u32 id, const acul::vector<string_view> &parts = {})
    {
        return acul::alloc<shortcut_input>(id, parts);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream shortcut_label;
    }
} // namespace auik
