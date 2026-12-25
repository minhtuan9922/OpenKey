# A real GTK4 text view that writes its text to a file at every change.
import sys, gi
gi.require_version('Gtk','4.0'); from gi.repository import Gtk, GLib
out=sys.argv[1]
def act(app):
    w=Gtk.ApplicationWindow(application=app,default_width=800,default_height=500); v=Gtk.TextView(); w.set_child(v); b=v.get_buffer()
    b.connect('changed',lambda b: open(out,'w').write(b.get_text(b.get_start_iter(),b.get_end_iter(),False)))
    open(out,'w').write(''); w.present(); v.grab_focus()
a=Gtk.Application(application_id='org.openkey.Field'); a.connect('activate',act); a.run([])
