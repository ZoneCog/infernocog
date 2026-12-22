# p9studio

A layout studio for plan9port's libdraw: describe a window in a text file,
watch it draw as you type, drag widgets around with the mouse, and generate a
C program from it.

    ./p9studio edit samples/mail.ui     # live preview and editor
    ./p9studio run samples/mail.ui      # generate C, compile, run the app
    ./p9studio shot samples/mail.ui     # render samples/mail.png

Needs plan9port, with `PLAN9` set (default `/usr/local/plan9`).

## The layout file

One widget per line:

    kind name x y w h [key=value ...]

- `x`, `y` below zero count from the right or bottom edge of the window.
- `w`, `h` of zero or less run to that edge, less the margin given.
  So `list inbox 12 56 -12 -40` keeps 12 pixels free on the right and 40 at the
  bottom however the window is resized.
- Later lines draw over earlier ones. `#` starts a comment line.
  Values with spaces take single quotes: `hint='Search mail'`.

`window title width height [theme=file]` sets the window.

| kind   | attributes                                                        |
|--------|-------------------------------------------------------------------|
| label  | `text`, `colour=dim\|accent`, `font=bold`, `align=center\|right`   |
| button | `text`, `style=primary`                                           |
| field  | `text`, `hint`                                                    |
| check  | `text`, `on=1`                                                    |
| list   | `items=a\|b\|c` or `items=@file`, `cols=170,380` (tabs split columns) |
| panel  | `border=tblr` (any of the four edges), `fill=bg\|field`            |

## Themes

A theme is `key value` lines: the colours `bg text dim panel border button
hover press accent accenttext field sel seltext` as `#RRGGBB`, plus `radius`,
`font` and `bold`. With no theme the runtime is dark; `samples/dark.theme`
spells those colours out and `samples/acme.theme` is the pale alternative.

## The studio

It reloads whenever the layout or its theme file changes.
A line that does not parse leaves the last good layout on screen and puts the
reason in a red strip.

Edit mode: click selects, drag moves, drag the bottom-right corner to resize
(both snap to 4 pixels), arrow keys nudge by one. Each change rewrites only
that widget's line in the file; comments and the other lines stay as written.

Button 3 opens the menu: **Try it** (the widgets respond and the strip names
the handler each would call), **Generate C**, **Save picture**, **Quit**.

## Generated code

`gen file.ui` writes two files beside the layout:

- `file.c`: the layout and theme as strings, the handler table and `threadmain`.
  Rewritten every time; list files are folded in, so the program needs no
  files at run time.
- `file_handlers.c`: yours. Created once with an empty `on_<name>` for each
  button, field, list and check, plus `appinit`. Later runs only append
  handlers for widgets that have none.

Handlers get `(UI*, Widget*)` and use `uitext`, `uisettext`, `uisetitems`,
`uisel`, `uichecked` and `uiwidget` from `ui.h`. `samples/mail_handlers.c` is a
worked example: search filters the list, the checkbox narrows it, selecting a
row reports in the status line.

## Files

- `ui.h`, `ui.c`: the widget runtime; the studio and generated apps share it,
  so the preview cannot drift from the program.
- `studio.c`: preview, editor and generator.
- `p9studio`: the wrapper script.
