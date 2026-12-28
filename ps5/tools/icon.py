"""Draws the app's icon (an original design). SPDX-License-Identifier: GPL-3.0-or-later   usage: icon.py OUT.png"""
import cairocffi as c, math, sys
N = 512; s = c.ImageSurface(c.FORMAT_ARGB32, N, N); x = c.Context(s)
g = c.LinearGradient(0, 0, N, N); g.add_color_stop_rgb(0, .05, .10, .22); g.add_color_stop_rgb(1, .02, .03, .09); x.set_source(g); x.paint()
def gear(cx, cy, r, teeth, depth, turn):
    for i in range(teeth):
        a = turn + 2 * math.pi * i / teeth; w = math.pi / teeth
        for t, rr in ((-.62, r), (-.38, r + depth), (.38, r + depth), (.62, r)): x.line_to(cx + rr * math.cos(a + t * w), cy + rr * math.sin(a + t * w))
    x.close_path()
x.set_fill_rule(c.FILL_RULE_EVEN_ODD)
gear(256, 214, 118, 12, 26, .13); x.new_sub_path(); x.arc(256, 214, 78, 0, 2 * math.pi)
g = c.LinearGradient(130, 80, 380, 350); g.add_color_stop_rgb(0, 1, .74, .25); g.add_color_stop_rgb(1, .93, .38, .10); x.set_source(g); x.fill()
x.move_to(226, 168); x.line_to(306, 214); x.line_to(226, 260); x.close_path(); x.set_line_join(c.LINE_JOIN_ROUND); x.set_line_width(14); x.set_source_rgb(.55, .86, 1); x.stroke_preserve(); x.fill()
x.select_font_face("DejaVu Sans", c.FONT_SLANT_NORMAL, c.FONT_WEIGHT_BOLD)
def text(t, y, size, col):
    x.set_font_size(size); e = x.text_extents(t); x.move_to(256 - e[2] / 2 - e[0], y); x.set_source_rgb(*col); x.show_text(t)
text("OpenRAC", 432, 82, (1, 1, 1)); text("unofficial PS5 port", 474, 27, (.62, .75, .9))
s.write_to_png(sys.argv[1])
