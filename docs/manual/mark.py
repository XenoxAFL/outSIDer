import cairocffi as cairo, sys, json
src_path, out_path, marks = sys.argv[1], sys.argv[2], json.loads(sys.argv[3])
src=cairo.ImageSurface.create_from_png(src_path)
W,H=src.get_width(),src.get_height()
s=cairo.ImageSurface(cairo.FORMAT_ARGB32,W,H); c=cairo.Context(s); c.set_source_surface(src,0,0); c.paint()
c.select_font_face('Montserrat',cairo.FONT_SLANT_NORMAL,cairo.FONT_WEIGHT_BOLD)
for n,x,y in marks:
    c.new_path(); c.arc(x,y,17,0,6.2832); c.set_source_rgb(0.91,0.58,0.29); c.fill_preserve()
    c.set_source_rgb(0.05,0.05,0.05); c.set_line_width(3); c.stroke()
    c.set_font_size(20); t=str(n); xb,yb,w,h,xa,ya=c.text_extents(t)
    c.move_to(x-xb-w/2, y+h/2); c.show_text(t); c.new_path()
s.write_to_png(out_path)
