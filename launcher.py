#!/usr/bin/env python3
"""Tkinter launcher for the compiled gol (Game of Life) binary, with an editable preview."""

import os
import subprocess
import sys
import tempfile
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

from patterns import CENTER, SIZE, PatternError, load_pattern, write_life106

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_BINARY = os.path.join(HERE, "gol.exe" if os.name == "nt" else "gol")
PATTERN_TYPES = [("Patterns", "*.rle *.cells *.lif *.life *.txt"), ("All files", "*")]

BACKGROUND = "#202020"
GRID_LINE = "#2e3436"
GRID_EDGE = "#888a85"
ALIVE_COLOR = "#73d216"


def build_command(binary, pattern="", torus=False, fullscreen=False):
    """Translate the chosen options into gol's command line."""
    cmd = [binary]
    if torus:
        cmd.append("-torus")
    if fullscreen:
        cmd.append("-fullscreen")
    if pattern:
        cmd += ["-pattern", pattern]
    return cmd


class Launcher(ttk.Frame):
    def __init__(self, master):
        super().__init__(master, padding=12)
        self.grid(sticky="nsew")
        master.columnconfigure(0, weight=1)
        master.rowconfigure(0, weight=1)
        self.columnconfigure(1, weight=1)
        self.rowconfigure(4, weight=1)

        self.binary = tk.StringVar(value=DEFAULT_BINARY)
        self.pattern = tk.StringVar()
        self.torus = tk.BooleanVar()
        self.fullscreen = tk.BooleanVar()

        self.cells = set()       # live cells of the preview, in grid coordinates
        self.items = {}          # canvas rectangle of each live cell
        self.loaded_path = ""    # pattern file the preview was loaded from
        self.edited = False
        self.paint = True
        self.cell = 12           # preview zoom in pixels per cell
        self.proc = None
        self.tmpfile = None

        ttk.Label(self, text="Program").grid(row=0, column=0, sticky="w", pady=2)
        ttk.Entry(self, textvariable=self.binary, width=48).grid(row=0, column=1, sticky="ew", padx=6)
        ttk.Button(self, text="Browse…", command=self.pick_binary).grid(row=0, column=2)

        ttk.Label(self, text="Pattern").grid(row=1, column=0, sticky="w", pady=2)
        entry = ttk.Entry(self, textvariable=self.pattern)
        entry.grid(row=1, column=1, sticky="ew", padx=6)
        entry.bind("<Return>", lambda event: self.load(self.pattern.get()))
        ttk.Button(self, text="Browse…", command=self.pick_pattern).grid(row=1, column=2)
        ttk.Button(self, text="Random", command=self.clear).grid(row=1, column=3, padx=(6, 0))

        ttk.Checkbutton(self, text="Torus (wrap around the edges)", variable=self.torus).grid(
            row=2, column=1, sticky="w", pady=(8, 0))
        ttk.Checkbutton(self, text="Fullscreen", variable=self.fullscreen).grid(
            row=3, column=1, sticky="w")

        view = ttk.Frame(self)
        view.grid(row=4, column=0, columnspan=4, sticky="nsew", pady=(10, 0))
        view.columnconfigure(0, weight=1)
        view.rowconfigure(0, weight=1)
        self.canvas = tk.Canvas(view, width=640, height=420, bg=BACKGROUND, highlightthickness=0)
        xbar = ttk.Scrollbar(view, orient="horizontal", command=self.canvas.xview)
        ybar = ttk.Scrollbar(view, orient="vertical", command=self.canvas.yview)
        self.canvas.configure(xscrollcommand=xbar.set, yscrollcommand=ybar.set)
        self.canvas.grid(row=0, column=0, sticky="nsew")
        ybar.grid(row=0, column=1, sticky="ns")
        xbar.grid(row=1, column=0, sticky="ew")
        self.canvas.bind("<Button-1>", self.on_press)
        self.canvas.bind("<B1-Motion>", self.on_drag)

        bar = ttk.Frame(self)
        bar.grid(row=5, column=0, columnspan=4, sticky="ew", pady=(6, 0))
        bar.columnconfigure(2, weight=1)
        ttk.Label(bar, text="Zoom").grid(row=0, column=0)
        self.zoom = ttk.Scale(bar, from_=3, to=24, orient="horizontal", length=140, command=self.on_zoom)
        self.zoom.set(self.cell)
        self.zoom.grid(row=0, column=1, padx=6)
        self.status = ttk.Label(bar)
        self.status.grid(row=0, column=2, sticky="e")

        self.start_button = ttk.Button(self, text="Start", command=self.start)
        self.start_button.grid(row=6, column=1, columnspan=3, sticky="e", pady=(10, 0))

        self.redraw()
        self.after_idle(self.center_on, CENTER, CENTER)

    # --- preview -----------------------------------------------------------

    def draw_cell(self, pos):
        x, y = pos
        s = self.cell
        return self.canvas.create_rectangle(x * s, y * s, (x + 1) * s, (y + 1) * s,
                                            fill=ALIVE_COLOR, outline="")

    def redraw(self):
        c = self.canvas
        total = SIZE * self.cell
        c.delete("all")
        c.configure(scrollregion=(0, 0, total, total))
        if self.cell >= 6:
            for i in range(SIZE + 1):
                p = i * self.cell
                c.create_line(p, 0, p, total, fill=GRID_LINE)
                c.create_line(0, p, total, p, fill=GRID_LINE)
        c.create_rectangle(0, 0, total, total, outline=GRID_EDGE)
        self.items = {pos: self.draw_cell(pos) for pos in self.cells}
        self.update_status()

    def view_size(self):
        w, h = self.canvas.winfo_width(), self.canvas.winfo_height()
        if w <= 1:
            w, h = int(self.canvas.cget("width")), int(self.canvas.cget("height"))
        return w, h

    def view_center(self):
        w, h = self.view_size()
        return (self.canvas.canvasx(w / 2) / self.cell, self.canvas.canvasy(h / 2) / self.cell)

    def center_on(self, gx, gy):
        w, h = self.view_size()
        total = SIZE * self.cell
        self.canvas.xview_moveto((gx * self.cell - w / 2) / total)
        self.canvas.yview_moveto((gy * self.cell - h / 2) / total)

    def on_zoom(self, value):
        cell = round(float(value))
        if cell == self.cell:
            return
        gx, gy = self.view_center()
        self.cell = cell
        self.redraw()
        self.center_on(gx, gy)

    def update_status(self):
        n = len(self.cells)
        if n == 0:
            text = "Empty: the game will start with a random soup"
        else:
            text = f"{n} live cell{'s' if n != 1 else ''}" + (" (edited)" if self.edited else "")
        self.status.configure(text=text)

    def cell_at(self, event):
        x = int(self.canvas.canvasx(event.x) // self.cell)
        y = int(self.canvas.canvasy(event.y) // self.cell)
        return (x, y) if 0 <= x < SIZE and 0 <= y < SIZE else None

    def set_cell(self, pos, alive):
        if alive == (pos in self.cells):
            return
        if alive:
            self.cells.add(pos)
            self.items[pos] = self.draw_cell(pos)
        else:
            self.cells.discard(pos)
            self.canvas.delete(self.items.pop(pos))
        self.edited = True
        self.update_status()

    def on_press(self, event):
        pos = self.cell_at(event)
        if pos is not None:
            self.paint = pos not in self.cells
            self.set_cell(pos, self.paint)

    def on_drag(self, event):
        pos = self.cell_at(event)
        if pos is not None:
            self.set_cell(pos, self.paint)

    # --- pattern loading ---------------------------------------------------

    def load(self, path):
        """Show the pattern as the game will place it; an empty path clears the preview."""
        cells = set()
        if path:
            try:
                cells = load_pattern(path)
            except (OSError, PatternError) as err:
                messagebox.showerror("gol", f"{path}: {err}")
                self.pattern.set(self.loaded_path)
                return False

        self.cells = cells
        self.loaded_path = path
        self.edited = False
        self.redraw()

        if cells:
            xs = [x for x, _ in cells]
            ys = [y for _, y in cells]
            self.center_on((min(xs) + max(xs) + 1) / 2, (min(ys) + max(ys) + 1) / 2)
        else:
            self.center_on(CENTER, CENTER)
        return True

    def clear(self):
        self.pattern.set("")
        self.load("")

    def pick_binary(self):
        path = filedialog.askopenfilename(title="Select the gol binary", initialdir=HERE)
        if path:
            self.binary.set(path)

    def pick_pattern(self):
        path = filedialog.askopenfilename(title="Select a pattern", filetypes=PATTERN_TYPES)
        if path:
            self.pattern.set(path)
            self.load(path)

    # --- running the game --------------------------------------------------

    def remove_tmpfile(self):
        if self.tmpfile:
            try:
                os.remove(self.tmpfile)
            except OSError:
                pass
            self.tmpfile = None

    def start(self):
        binary = self.binary.get()
        if not os.path.isfile(binary):
            messagebox.showerror("gol", f"Program not found:\n{binary}")
            return

        path = self.pattern.get()
        if path != self.loaded_path and not self.load(path):
            return

        # The game reads the preview (including manual edits) from a temporary file.
        pattern = ""
        if self.cells:
            fd, pattern = tempfile.mkstemp(prefix="gol-", suffix=".life")
            os.close(fd)
            self.tmpfile = pattern
            write_life106(self.cells, pattern)

        cmd = build_command(binary, pattern, self.torus.get(), self.fullscreen.get())
        try:
            self.proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                                         stderr=subprocess.PIPE, text=True)
        except OSError as err:
            self.remove_tmpfile()
            messagebox.showerror("gol", str(err))
            return

        self.start_button.state(["disabled"])
        self.after(200, self.poll)

    def poll(self):
        if self.proc.poll() is None:
            self.after(200, self.poll)
            return

        code = self.proc.returncode
        err = self.proc.stderr.read().strip()
        self.proc.stderr.close()
        self.proc = None
        self.remove_tmpfile()
        self.start_button.state(["!disabled"])

        if code != 0:
            messagebox.showerror("gol", err or f"gol exited with code {code}")


def apply_theme():
    """Keep the native theme on Windows and macOS; elsewhere use Sun Valley if installed, else clam."""
    if os.name == "nt" or sys.platform == "darwin":
        return
    try:
        import sv_ttk
    except ImportError:
        ttk.Style().theme_use("clam")
    else:
        sv_ttk.set_theme("light")


def main():
    root = tk.Tk()
    apply_theme()
    root.title("Game of Life")
    Launcher(root)
    root.mainloop()


if __name__ == "__main__":
    main()
