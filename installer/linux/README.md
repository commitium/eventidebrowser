# Eventide installer (Linux)

GTK 3 + C++ graphical installer. Built and bundled by `./eventide package`;
build alone with `./eventide installer [--screenshots DIR]`.

```
eventide-installer                         GUI
eventide-installer --unattended            CLI; prints "progress <0..1> <text>"
    [--scope=user|system] [--no-menu] [--desktop-shortcut] [--payload=DIR]
eventide-installer --screenshot=F.png --page=setup|system|progress|done|error
```

The GUI never writes files itself: it runs the binary again with
`--unattended` (through `pkexec` for system scope) and follows its progress.
Styling lives in `data/style.css`; colours come from the logo. Labels with
letter-spacing get it in code (`Label()` in `src/main.cc`), because GTK 3
leaves CSS letter-spacing out of label measurement and tracked labels wrap.
