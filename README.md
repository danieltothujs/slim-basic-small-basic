# Slim Basic

### Bringing Small Basic back to life. Native. Independent. No .NET.

Small Basic made programming feel possible: a few readable commands, a blank canvas, and something you could proudly call your own.

**Slim Basic brings that spirit forward.** It is an independent reimplementation of the Small Basic language, compiler, and runtime, written in C. Familiar BASIC programs become native executables, with a lightweight browser IDE to help you get from your first line to your next idea.

The goal is simple: keep Small Basic approachable, keep it available, and give it room to grow.

## Download for Windows

[**Download Slim Basic for Windows**](https://drive.google.com/file/d/12Zs8Mexfy9S1U2ZFAZDQT-45spq8PcDN/view?usp=sharing)

Download the ZIP, extract it, and open **slimbasic.exe**. No installation needed!

Requires Windows 10 or 11 (64-bit).

## Familiar language, fresh foundations

- **Start creating quickly.** A clean editor with syntax highlighting, code completion, and a searchable command guide with examples.
- **Make things move.** Graphics, turtle drawing, animated shapes, buttons, text boxes, and mouse and keyboard events.
- **Go beyond the canvas.** Arrays, stacks, timers, Unicode text, images, and sound.
- **Build native applications.** Compile to an executable or export C source. No .NET runtime or JavaScript build toolchain required.
- **Keep it yours.** An MIT-licensed C codebase with the editor assets embedded for offline use.

## Draw your first idea

```basic
GraphicsWindow.Title = "Hello, Slim Basic!"
GraphicsWindow.PenColor = "SteelBlue"
Turtle.Speed = 10

For i = 1 To 36
  Turtle.Move(100)
  Turtle.Turn(170)
EndFor
```

## Get started

**Linux** — build and launch from the repository root:

```sh
gcc -std=c11 -O2 main.c -o slimbasic -lm -ldl
./slimbasic
```

**Windows / MinGW-w64:**

```sh
gcc -std=c11 -O2 -finput-charset=UTF-8 main.c -o slimbasic.exe -lm -lcomdlg32 -lws2_32
```

Use a modern browser for the IDE and a GCC-compatible compiler for compiling programs. Graphics and audio require SDL2 2.0.7+. Optional libraries add image formats, network loading, and richer text rendering. Linux file dialogs use Zenity or KDialog.

```sh
./slimbasic program.sb                   # Open in the IDE
./slimbasic --run program.sb             # Compile and run
./slimbasic --check program.sb           # Check syntax and APIs
./slimbasic --build program.sb -o app     # Export an executable
./slimbasic --emit-c program.sb -o app.c  # Export C source
```

## Help shape the next chapter

Slim Basic is actively growing. Small Basic compatibility is incomplete; some programs need changes. Linux compiler, runtime, editor, and export tests have passed. Windows support is implemented but still needs build and desktop validation.

Contribute an API implementation, a test, a small example, or a bug report. Every working program helps bring more of Small Basic back to life.

---

**MIT licensed.** See the source for license and embedded-font notices. Dependencies retain their own licenses. Slim Basic is independent and is not affiliated with Microsoft.
