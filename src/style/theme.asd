@color-surface: (38, 38, 39)
@color-surface-light: (58, 58, 59)
@color-surface-dark: (30, 30, 31)
@color-popup: (24, 24, 25)
@color-hover: (255, 255, 255, 0.15)
@color-border: (51, 51, 51)
@color-accent: (72, 114, 255)
@color-accent-hover: (91, 130, 255)
@color-text: (230, 230, 230)
@color-picker-size: 185px

@base-text-size: 9
@text-size: @(@base-text-size * 1pt)
@caption-size: @((@base-text-size - 1) * 1pt)
@heading-size: @((@base-text-size + 3.5) * 1pt)

global at #0:
    color: @color-text
    font-family: @font(0)
    font-size: @text-size
    margin: (3px, 0px)
    inline-spacing: 4px
    size: (fill, fit)

caret:
    padding: (0px, 1px)
    bg-color: @color-text

multiline-caret extends @caret

no-pad:
    margin: 0px

placeholder:
    margin: 0px
    color: (230, 230, 230, 0.5)

selection:
    bg-color: (72, 114, 255, 0.5)

rubber-band:
    bg-color: (72, 114, 255, 0.5)
    border: 1px (72, 114, 255, 0.8)

text-drag-icon:
    bg-color: (204, 204, 204)

column:
    inline-spacing: 8px

table:
    margin: (5px, 0px)
    bg-color: @color-surface-dark
    border: 1px @color-border
    radius: 4px

table-header-cell:
    margin: 0px
    padding: (0px, 8px)
    bg-color: @color-surface-light
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-hover

table-cell:
    margin: 0px
    padding: (0px, 8px)
    border-bottom: 1px @color-border
    align:
        vertical: center

shortcut:
    margin: 0px
    inline-spacing: 5px

shortcut-key:
    margin: 0px
    padding: (4px, 8px)
    bg-color: @color-surface-light
    radius: 5px

shortcut-key-text:
    margin: 0px
    font-size: @caption-size

shortcut-input:
    align:
        horizontal: center
        vertical: center
    margin: (8px, 0px)
    padding: (8px, 10px)
    min-height: 36px
    bg-color: @color-surface-dark
    border: 1px @color-border
    radius: 4px

shortcut-input-caret:
    margin: 0px
    color: @color-text

table-row-alt:
    margin: 0px
    bg-color: (255, 255, 255, 0.035)

table-resize-border:
    margin: (2px, 2px)
    padding: 6px
    @hover:
        bg-color: @color-accent
    @active:
        bg-color: @color-accent

table-tree-resize-border:
    margin: (2px, 2px)
    padding: 0.5px
    bg-color: @color-surface-light
    @hover:
        bg-color: @color-accent
        border: 1px @color-accent
    @active:
        bg-color: @color-accent
        border: 1px @color-accent

@dockspace-resize-helper-base:
    margin: 8px
    padding: 2px
    bg-color: @color-surface-light
    @focus:
        bg-color: @color-accent
    @active:
        bg-color: @color-accent

dockspace-resize-helper extends @dockspace-resize-helper-base:
    @hover:
        bg-color: @color-surface-light

dockspace-resize-helper-drag extends @dockspace-resize-helper-base:
    @hover:
        bg-color: @color-accent

dockspace-drop-zone:
    bg-color: (72, 114, 255, 0.5)

dockspace:
    padding: 0px
    inline-spacing: 0px

dockspace-node:
    radius: 0px

dock-node-tab-panel:
    margin: 0px
    bg-color: @color-surface-dark

dock-tabbar:
    width: fill
    height: fit
    margin: (4px, 0px)
    inline-spacing: 0px

dock-tabbar-menu:
    margin: (-2px, 4px, 0px, 4px)
    padding: 6px
    radius: 5px
    color: (220, 220, 220)
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: disabled

dock-tab-item:
    margin: (0px, 2px)
    padding: (4px, 12px)
    @hover:
        bg-color: @color-hover
        radius: 5px

dock-tab-item-selected:
    margin: (0px, 2px)
    padding: (4px, 12px)
    bg-color: @color-surface-light
    radius: 5px
    @hover:
        bg-color: (255, 255, 255, 0.22)

tree:
    width: fit
    height: fit
    margin: 0px

tree-cell:
    margin: (0px, 5px)
    padding: (4px, 4px)

tree-row-alt:
    margin: 0px
    bg-color: (34, 34, 35)

tree-line:
    margin: 0px
    bg-color: (255, 255, 255, 0.2)
    border: 1px solid

tree-collapse-icon:
    margin: (4px, 0px)
    padding: (0px, 3px, 0px, 7px)
    color: @color-text

@collapse-header-base:
    padding: (4px, 0px)
    bg-color: (52, 52, 53)
    radius: 6px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

collapse-header extends @collapse-header-base

collapse-header-closed extends @collapse-header-base

collapse-header-content:
    margin: (0px, 0px)
    padding: (5px, 0px, 5px, 4px)

collapse-header-trigger:
    margin: (0px, 6px, 0px, 9px)

window:
    min-width: 160px
    min-height: 120px
    padding: (10px, 8px)
    bg-color: @color-surface
    border: 1px @color-border
    radius: 6px
    overflow: auto

@dock-window-default:
    min-width: @(220px * @dpi)
    border: disabled
    radius: disabled

docked-window extends @window, @dock-window-default

modal-backdrop:
    bg-color: (0, 0, 0, 0.5)

modal-window:
    padding: (12px, 16px)
    bg-color: @color-surface
    border: 1px (70, 70, 73)
    radius: 10px

window-header:
    margin: 0px
    padding: 6px
    bg-color: @color-surface-dark
    radius: (10px, 10px, 0px, 0px)

titlebar:
    bg-color: @color-surface-dark

titlebar-icon:
    margin: (0px, 8px)

text-button:
    width: fit
    height: fit
    padding: (6px, 16px)
    font-size: @text-size
    align:
        horizontal: center
    bg-color: @color-surface-light
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

accent-text-button:
    min-width: 60px
    width: fit
    height: fit
    padding: (6px, 16px)
    font-size: @text-size
    align:
        horizontal: center
    bg-color: @color-surface-light
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

transparent-button:
    min-width: 60px
    width: fit
    height: fit
    align:
        horizontal: center
    padding: (6px, 16px)
    font-size: @text-size
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: disabled

modal-title:
    margin: (10px, 0px, 10px, 0px)
    font-size: @heading-size
    font-family: @font(1)

modal-message-area:
    margin: (16px, 10px, 12px, 10px)

modal-icon:
    width: fit
    height: fit
    margin: (0px, 0px, 10px, 0px)

modal-batch-label:
    font-size: @caption-size

modal-controls-area:
    margin: (15px, 0px, 6px, 0px)

image-button:
    padding: 6px
    bg-color: @color-surface-light
    radius: 4px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

@textbox-base:
    align:
        vertical: center
    inline-spacing: @(7px * @dpi)
    padding: (4px, 9px)
    font-size: @text-size
    bg-color: @color-surface-light
    radius: 6px

textbox extends @textbox-base

textbox-affix:
    margin: 0px
    padding: 0px
    font-size: @caption-size
    color: (164, 164, 168)

multiline-textbox:
    min-width: 160px
    padding: (4px, 8px)
    align:
        vertical: top
    text:
        wrap: normal
        overflow: clip
    bg-color: @color-surface-light
    radius: 4px

checkbox:
    padding: @(3px * @dpi)
    bg-color: @color-surface-light
    radius: @(4px * @dpi)
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

radio-button:
    padding: @(9px * @dpi)
    bg-color: @color-surface-light
    radius: @(9px * @dpi)
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

radio-button-indicator:
    margin: 0px
    padding: @(4px * @dpi)
    bg-color: @color-text
    radius: @(4px * @dpi)

switch-button:
    padding: (@(4px * @dpi), @(6px * @dpi))
    bg-color: @color-surface-light
    radius: @(8px * @dpi)
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light

switch-button-on:
    padding: (@(4px * @dpi), @(6px * @dpi))
    bg-color: @color-accent
    radius: @(8px * @dpi)
    @hover:
        bg-color: @color-accent-hover

switch-button-grab:
    padding: @(5px * @dpi)
    bg-color: @color-text
    radius: @(5px * @dpi)

combo-box:
    padding: (4px, 9px)
    font-size: @text-size
    bg-color: @color-surface-light
    radius: 6px
    @hover:
        bg-color: @color-hover
    @focus:
        radius: (6px, 6px, 0px, 0px)

combo-box-popup:
    margin: 0px
    padding: (2px, 0px)
    max-height: @(280px * @dpi)
    bg-color: @color-popup
    radius: (0px, 0px, 6px, 6px)
    overflow:
        horizontal: hidden
        vertical: auto

combo-box-item:
    margin: (2px, 4px)
    padding: (4px, 8px)
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light
    @focus:
        bg-color: @color-surface-light

combo-box-item-multi:
    margin: (2px, 4px)
    padding: (3px, 26px, 3px, 6px)
    radius: 5px
    align:
        vertical: center
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light
    @focus:
        bg-color: @color-surface-light

combo-box-item-selected:
    margin: (2px, 4px)
    padding: (4px, 8px)
    bg-color: @color-surface-light
    radius: 5px
    @hover:
        bg-color: (68, 68, 69)
    @focus:
        bg-color: (68, 68, 69)

tabbar:
    width: fit
    height: fit

tabbar-item:
    margin: 0px
    padding: (4px, 8px)
    align:
        vertical: center
    bg-color: @color-surface-light
    radius: 5px
    @hover:
        bg-color: @color-hover

tabbar-item-selected:
    margin: 0px
    padding: (4px, 8px)
    align:
        vertical: center
    bg-color: @color-accent
    radius: 5px
    @hover:
        bg-color: @color-accent-hover
    @focus:
        bg-color: @color-accent-hover

tabbar-change-icon:
    width: @(8px * @dpi)
    height: @(8px * @dpi)
    margin: (0px, @(8px * @dpi))
    bg-color: (190, 190, 190)
    radius: @(4px * @dpi)

tabbar-popup-button:
    margin: 0px
    padding: (5px, 8px)
    radius: 4px
    @hover:
        bg-color: @color-hover
    @focus:
        bg-color: @color-surface-light

tabbar-popup:
    margin: 0px
    padding: (2px, 0px)
    min-height: @(96px * @dpi)
    max-height: @(280px * @dpi)
    bg-color: @color-popup
    radius: 4px
    overflow: auto

tabbar-popup-item:
    margin: (2px, 4px)
    padding: (4px, 8px)
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light
    @focus:
        bg-color: @color-surface-light

close-button:
    width: @(20px * @dpi)
    height: @(20px * @dpi)
    margin: (0px, 2px)
    padding: @(2px * @dpi)
    align:
        horizontal: center
        vertical: center
    radius: 12px
    @hover:
        bg-color: (255, 255, 255, 0.15)
    @active:
        bg-color: @color-surface-light

window-caption-button:
    margin: 0px
    align:
        horizontal: center
        vertical: center
    @hover:
        bg-color: (255, 255, 255, 0.15)
    @active:
        bg-color: @color-surface-light

window-caption-close-button:
    margin: 0px
    align:
        horizontal: center
        vertical: center
    radius: 0px
    @hover:
        bg-color: (193, 42, 28)
    @active:
        bg-color: (193, 42, 28)

window-menu-bar:
    width: fit
    height: fit
    margin: 0px
    bg-color: (0, 0, 0, 0.15)

main-menu-bar:
    margin: 0px
    bg-color: @color-surface-dark

titlebar-menu-bar:
    width: fit
    height: fit
    margin: (0px, 8px)
    inline-spacing: 0px

@menu-bar-item-base:
    margin: (2px, 2px)
    padding: (2px, 8px)
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light
    @focus:
        bg-color: @color-hover

menu-bar-item extends @menu-bar-item-base

main-menu-item extends @menu-bar-item-base

titlebar-menu-item:
    margin: 0px
    padding: (4px, 8px)
    align:
        vertical: center
    radius: 5px
    @hover:
        bg-color: @color-hover
    @active:
        bg-color: @color-surface-light
    @focus:
        bg-color: (255, 255, 255, 0.08)

menu-shortcut:
    margin: (0px, 0px, 0px, 50px)
    color: (184, 184, 184)

menu-popup:
    padding: 4px
    bg-color: @color-popup
    radius: 6px
    overflow: auto
    border: 1px @color-border

separator:
    margin: (2px, 4px)
    padding: 0.5px
    bg-color: (77, 77, 77)

slider:
    padding: (4px, 0px)
    bg-color: @color-surface-light
    radius: 4px
    @active:
        bg-color: @color-accent

progress-bar:
    padding: (4px, 0px)
    bg-color: @color-surface-light
    radius: 2.5px

progress-bar-active:
    padding: (4px, 0px)
    bg-color: @color-accent
    radius: 2.5px

slider-grab:
    margin: (4px, 0px)
    padding: 6px
    bg-color: @color-text
    radius: 6px
    @hover:
        margin: (0px, -4px)
        padding: 10px
        border: 4px (255, 255, 255, 0.25)
        radius: 10px
    @active:
        margin: (0px, -4px)
        padding: 10px
        border: 4px (255, 255, 255, 0.35)
        radius: 10px

gradient-slider-grab:
    padding: 5px
    bg-color: @color-text
    border: 1.5px (0, 0, 0, 0.5)
    radius: 5px

gradient-slider-grab-border:
    padding: 8px
    bg-color: @color-text
    border: 1.5px (0, 0, 0, 0.5)
    radius: 8px

gradient-slider:
    padding: (4px, 0px)
    bg-color: @color-surface-light
    radius: 2.5px

tooltip:
    margin: 0px
    padding: (6px, 10px)
    inline-spacing: 4px
    bg-color: (15, 15, 16)
    radius: 5px
    color: (235, 235, 235)

scrollbar-track:
    margin: 0px
    padding: 2px

@scrollbar-thumb-base:
    margin: 0px
    padding: (0px, 3px)
    bg-color: (89, 89, 89)
    radius: 2px
    @hover:
        bg-color: (128, 128, 128)
    @active:
        bg-color: (128, 128, 128)

scrollbar-thumb extends @scrollbar-thumb-base

scrollbar-track-internal:
    margin: 4px

scrollbar-thumb-internal extends @scrollbar-thumb-base

modal-primary-button extends @accent-text-button:
    bg-color: @color-accent
    @hover:
        bg-color: @color-accent-hover

modal-body:
    margin: 0px
    color: (196, 196, 200)
