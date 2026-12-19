# kit

A themed widget framework for Plan 9's `draw(3)`: design tokens, a
component set, vector icons, flexible layout and app templates, written
in C against `libdraw`. It builds today with plan9port; the one file
that differs on Plan 9 proper is isolated (see *Porting*).

![gallery](shots/gallery-dark.png)

## Quick start

    tools/kit make                       # build o/libkit.a and o/kitview
    tools/kit test                       # logic tests, template builds, picture tests
    tools/kit view examples/gallery.ui   # every element; edits to the file reload live
    tools/kit new list-detail myapp      # start an app from a template
    tools/kit run myapp/app.ui           # generate C, compile, start

`tools/kit` finds plan9port by itself: `$PLAN9`, `/usr/local/plan9`, or a
`plan9port` folder beside this one. With plan9port's `bin` on your path
you can also run `mk` and `mk test` directly.

`kit view` has a right-button menu: dark theme, light theme, theme from
the file, generate C, quit.

## How it is put together

Each layer only knows the ones above it in this list.

| Layer | Files | What it owns |
|---|---|---|
| Platform | `src/plat_*.c` | Opening and resizing the window. Nothing else differs between systems. |
| Paint | `src/paint.c` | The effects `libdraw` lacks: smooth rounded shapes, outlines, soft shadows, icons. |
| Theme | `src/theme.c`, `themes/*.theme` | Design tokens: colours, fonts, radius, control height, spacing unit. |
| Tree | `src/kit.c` | Elements, the layout language, writing a layout back out. |
| Layout | `src/layout.c`, `src/w_box.c` | Natural sizes, then rows and columns hand out space. |
| Input | `src/event.c` | Hover, press, keyboard focus, Tab order. |
| Widgets | `src/w_*.c` | One file per element (or pair of similar ones). |
| Tools | `tools/` | `kitview` (preview, generator, renderer), `kit` (front end), `mkdata`. |

`include/kit.h` is the whole public interface.

### How the effects are drawn

`draw(3)` has one primitive that makes all of this possible: draw a
colour *through a mask*. The paint layer computes small greyscale masks
whose edge pixels hold the fraction of the pixel covered, keeps them on
the display server, and reuses them:

- **Rounded shapes** (`kfill`): one disc mask per radius; four corner draws plus three rectangles. Pills and discs are the same call with a large radius.
- **Outlines** (`kstroke`): a ring mask per radius and width.
- **Shadows** (`kshadow`): one corner tile and a one-pixel edge profile per (radius, blur, strength); the server replicates the profile along each edge, so a shadow of any size costs nine draws.
- **Icons** (`kicon`): strokes on a 24-unit grid, turned into a mask at whatever pixel size is asked for.

Not there yet: gradients, blur behind a surface, animation.

## The layout language

One element per line. Children are indented one tab further than their
parent. Values with spaces are quoted with single quotes.

    window 480 300 title=App theme=dark

    col gap=0
    	row pad=10,16 bg=surface border=bottom
    		label text=App style=title
    		spacer
    		button id=ok text=OK variant=primary icon=check

Every element takes `id=`, `w=`, `h=`, `grow=`, `disabled=1`, `hidden=1`.
Space is in pixels; boxes default to a gap of two spacing units.

| Element | Settings |
|---|---|
| `row`, `col` | `pad=N` or `pad=V,H`, `gap=`, `align=start\|center\|end\|stretch`, `bg=<token>`, `border=top\|bottom\|left\|right\|all` |
| `stack` | shows only the child numbered `value=`; pair with `tabs for=` |
| `card` | a raised surface; `elevation=0..3` |
| `label` | `text=`, `style=title\|bold`, `tone=<token>`, `align=left\|center\|right` |
| `icon` | `icon=<name>`, `size=`, `tone=<token>` |
| `button` | `text=` and/or `icon=`, `variant=primary\|secondary\|ghost\|danger` |
| `field` | `text=`, `hint=`, `icon=` |
| `check`, `switch` | `text=`, `on=1` |
| `slider` | `value=0..100` |
| `list` | `items=a\|b\|c` or `items=@file`, `cols=180,0` (tab-separated columns), `value=` selected row |
| `tabs` | `items=a\|b\|c`, `for=<stack id>` |
| `divider`, `spacer` | a hairline; flexible empty space |

## Themes

A theme is a text file of tokens. Widgets never use literal colours,
so a new theme restyles everything.

    bg surface raised border text muted primary primaryhover onprimary
    danger ondanger hover press field select onselect focus      (RRGGBB)
    font bold title                                               (font paths)
    radius control space                                          (pixels)

`dark` (the default) and `light` are built in. `theme=my.theme` on the
window line loads a file; tokens it leaves out keep their dark values.

## Writing app code

`kit gen app.ui` writes `app.c` (rewritten every time) and
`app_handlers.c` (yours; created once, later only given empty handlers
for new ids). A handler looks like:

    void
    on_save(Kevent *e)
    {
    	Knode *name = kitget(e->kit, "name");

    	if(e->type == Kclick)
    		ksettext(kitget(e->kit, "status"), name->text);
    }

Event types: `Kclick` (button), `Kchange` (field edit, check, switch,
slider, tabs), `Ksubmit` (Enter in a field or list), `Kselect` (list row).
State is in the node: `text`, `value`, `item[]`, `disabled`, `hidden`.

## Extending it

**A widget.** Copy the closest `src/w_*.c`. Fill in a `Kclass`: `init`
(check attributes), `measure` (set `n->want`), `draw`, and `mouse`/`key`
if it reacts. Draw only with theme tokens and the paint calls. Add the
class to `src/classes.c` and the file to `SRC` in `mkfile`. Add it to
`examples/gallery.ui`, add a check to `tests/t_layout.c`, then
`tests/run -u` to record the new reference pictures. Applications can
also add their own without touching the library: `kregister(&myclass)`.

**An icon.** Add `icons/<name>.icon` (format in `icons/README`), run
`mk data`.

**A built-in theme.** Add `themes/<name>.theme`, run `mk data`.

**A template.** Add `templates/<name>/app.ui` and `app_handlers.c`.
`mk test` builds every template.

## Tests

`mk test` runs three groups:

1. `tests/t_layout.c`: parsing, error messages, layout arithmetic, clicks, keyboard focus, text editing, slider dragging, format round trip. Needs no display.
2. Every template is generated and compiled.
3. The gallery is rendered in both themes and compared byte for byte with `tests/golden/`. Needs a display. After an intended visual change, `tests/run -u`.

## Porting

- **plan9port**: what `mkfile` builds. Fonts come from `fontsrv` (`/mnt/font/...` paths in the themes).
- **Plan 9 proper** (4th edition, 9front, cogplan9): `src/plat_plan9.c` and `src/mkfile.plan9` are written but have **not been compiled or run** there. Besides the platform file, the themes need font paths that exist on that system (for example `/lib/font/bit/lucidasans/unicode.8.font`), or TrueType fonts converted to subfonts for the same look.
- **Inferno**: applications there are written in Limbo, so the C does not carry over. The design does: the Draw module has the same draw-through-a-mask operation, so the paint layer, tokens and layout language could be reimplemented as a Limbo module.

## Known gaps

No menus, dialogs, tooltips, multi-line text, scrolling containers,
text selection or clipboard yet. Shift-Tab does not go backwards. No
accessibility interface. Window contents are redrawn whole on each
change, which is fine at this size and would need damage tracking for
very large trees.
