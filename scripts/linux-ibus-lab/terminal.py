import sys,gi
gi.require_version('Gtk','3.0'); gi.require_version('Vte','2.91')
from gi.repository import Gtk,Vte,GLib
GLib.set_prgname('org.openkey.Field'); w=Gtk.Window(); t=Vte.Terminal(); w.add(t); w.set_default_size(800,500)
t.spawn_async(Vte.PtyFlags.DEFAULT,None,sys.argv[1:],None,0,None,None,-1,None,None)
w.show_all(); t.grab_focus(); Gtk.main()
