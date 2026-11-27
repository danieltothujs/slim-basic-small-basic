# Slim Basic

### Small language. Native execution. No .NET required.

Slim Basic is an independent implementation of the Small Basic programming language, written in C and designed for cross-platform use.

It combines a minimal browser-based editor with a native compiler and runtime. Programs compile to native executables, while graphics and audio run through native system libraries.

**No .NET runtime, browser plugin, or JavaScript build toolchain is required.**

> Slim Basic is under active development. It implements a growing subset of the Small Basic API; full compatibility is a work in progress.

## Why Slim Basic?

Small Basic makes programming approachable through a readable language and straightforward commands. Slim Basic brings that programming model to an independent native implementation without depending on .NET.

The project focuses on:

- **A simple editing experience** — a clean browser interface without distracting panels.
- **Native programs** — compile and run BASIC source as native executables.
- **An independent runtime** — implemented in C, without a .NET dependency.
- **Cross-platform design** — shared compiler and runtime code with platform-specific services where needed.
- **Unicode support** — UTF-8 source, Unicode identifiers and strings, and scalable text rendering.

## Features

### Minimal browser IDE

- Syntax highlighting and caret-positioned code completion
- Searchable command reference with usage examples
- Find and replace, undo and redo, and standard clipboard editing
- Native Open, Save As, and Export dialogs
- Separate terminal windows for program input and output
- Run and Stop controls
- Light and dark themes
- Embedded frontend assets for offline use

### Native compiler and runtime

- Native C code generation and executable compilation
- Variables, expressions, conditions, loops, labels, and subroutines
- Arrays, stacks, timers, and event handlers
- Graphics primitives, turtle graphics, shapes, and animations
- Local and HTTP/HTTPS image loading
- Image transparency, scaling, and shape rotation
- Asynchronous WAV playback and sound mixing
- Unicode vector text through Pango/Cairo

Support varies by API and installed runtime dependencies. See the compatibility notes below.

## A first program

```basic
TextWindow.Write("What is your name? ")
name = TextWindow.Read()
TextWindow.WriteLine("Hello, " + name + "!")
```

A little graphics:

```basic
GraphicsWindow.Title = "Hello from Slim Basic"
GraphicsWindow.BackgroundColor = "White"
GraphicsWindow.PenColor = "SteelBlue"
Turtle.Speed = 10

For i = 1 To 36
  Turtle.Move(100)
  Turtle.Turn(170)
EndFor
```

## Build

### Linux

From the repository root:

```sh
gcc -std=c11 -O2 -Wall -Wextra main.c -o slimbasic -lm -ldl
```

Launch the editor:

```sh
./slimbasic
```

The application opens the browser interface and prints a local session URL.

### Windows

Build with MinGW-w64:

```sh
gcc -std=c11 -O2 -Wall -Wextra -finput-charset=UTF-8 main.c \
  -o slimbasic.exe -lm -lcomdlg32 -lws2_32
```

Windows support is implemented but has not yet been verified through a complete build and desktop test cycle.

### Runtime dependencies

Install the libraries needed for the features you use:

| Component | Purpose |
| --- | --- |
| A modern browser | Browser-based editor |
| GCC-compatible compiler | Native program compilation |
| SDL2 2.0.7+ | Native graphics and audio |
| Cairo/Pango | PNG loading, vector text, font shaping and fallback |
| libcurl | HTTP/HTTPS asset loading |
| SDL2_image, optional | Additional image formats |
| Zenity or KDialog on Linux | Native file dialogs |
| A supported terminal emulator on Linux | Separate program terminal windows |

Typical supported Linux terminals include Xterm, Xfce Terminal, GNOME Terminal, Konsole, and MATE Terminal.

## Command-line usage

```sh
# Open a program in the browser editor
./slimbasic program.sb

# Compile and run in the current terminal
./slimbasic --run program.sb

# Check syntax and API usage
./slimbasic --check program.sb

# Generate C source
./slimbasic --emit-c program.sb -o program.c

# Export a native executable
./slimbasic --build program.sb -o program

# Start the editor without opening a browser automatically
./slimbasic --web program.sb --no-browser

# Show all command-line options
./slimbasic --help
```

Linux console exports are statically linked. Graphical and media exports can bundle native runtime libraries and the ELF loader.

External assets, fonts, desktop services, and graphics drivers may still be required on the target machine. Exported applications target the platform on which they are built.

## Editor shortcuts

| Shortcut | Action |
| --- | --- |
| F5 | Run |
| F6 | Stop |
| Ctrl+N | New program |
| Ctrl+O | Open |
| Ctrl+S | Save |
| Ctrl+Shift+S | Save As |
| Ctrl+E | Export executable |
| Ctrl+F | Find and replace |
| Ctrl+Space | Code completion |
| Ctrl+Z | Undo |
| Ctrl+Y / Ctrl+Shift+Z | Redo |
| Ctrl+plus / minus | Change editor font size |
| Ctrl+0 | Reset editor font size |

Some shortcuts may be reserved by the browser or operating system. Toolbar controls provide the corresponding actions.

## Compatibility and project status

Slim Basic is an independent implementation, not a replacement for every feature of Microsoft Small Basic.

The current compatibility audit covers **156 API entries**:

- **77 have implementations.**
- **76 are not yet implemented.**
- **3 remain explicit placeholders.**

Missing functionality includes Controls, File, Dictionary, and portions of the Shapes, Sound, TextWindow, and other APIs.

Existing implementations also have practical limits: audio playback currently supports WAV, some image formats require SDL2_image, and font rendering depends on installed fonts and Pango/Cairo.

### Platform validation

- **Linux:** compiler, runtime, native editor, media, terminal integration, and export regression tests have passed.
- **Windows:** code paths are present; build and desktop validation remain outstanding.
- **Other platforms:** portability is a design goal, not a claim of verified support.
- **Browser interface:** automated rendered-layout and interaction verification remains outstanding.

Programs that use unsupported APIs or unavailable external services may require changes.

## Development

The application is assembled from `main.c` and private implementation modules under `src/`.

The compiler embeds its runtime into generated C programs. The browser interface is also embedded in the executable, allowing the editor to run without a separate frontend installation.

Contributions are welcome, particularly in:

- Implementing missing Small Basic APIs
- Adding compatibility and regression tests
- Improving Windows support
- Verifying Unicode input and browser behavior
- Improving portability, performance, and accessibility

When reporting a problem, include a minimal BASIC program, your operating system, compiler version, and any relevant error output.

## Independence

Slim Basic is an independent project and is not affiliated with, endorsed by, or maintained by Microsoft.

Small Basic and other product names belong to their respective owners.

## License

Slim Basic is distributed under the MIT License. License text and retained embedded-font notices are included in the source code.

Native libraries and fonts retain their respective licenses.
