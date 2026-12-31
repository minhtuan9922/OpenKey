import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Shell from 'gi://Shell';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {FocusState, OVERVIEW_ID, isShortcut} from './focusState.js';
import {XML} from './protocol.js';

export default class OpenKeyAppIdentity extends Extension {
    enable() {
        this._state = new FocusState(GLib.uuid_string_random());
        this._signals = [];
        try {
            this._object = Gio.DBusExportedObject.wrapJSObject(XML, this);
            this._object.export(Gio.DBus.session, '/org/openkey/FocusedApplication');
            this._connect(global.display, 'notify::focus-window');
            this._connect(Main.sessionMode, 'updated');
            this._connect(Main.overview, 'showing');
            this._connect(Main.overview, 'hiding');
            this._connect(Main.overview, 'hidden');
            // ArcMenu announces nothing, but takes and returns the key focus.
            this._connect(global.stage, 'notify::key-focus', () => {
                if (this._searching() !== (this._state.appId === OVERVIEW_ID))
                    this._refresh(true);
            });
            // The search field reaches the input method only with its first letter.
            this._connect(global.stage, 'captured-event', (_stage, event) => this._shortcut(event));
            this._refresh(true);
        } catch (error) {
            this.disable();
            throw error;
        }
    }
    _connect(object, signal, callback = () => this._refresh(true)) {
        this._signals.push([object, object.connect(signal, callback)]);
    }
    _searching() {
        // The search is itself one modal; a second is a dialog or menu above it.
        if (Main.sessionMode.isLocked || Main.sessionMode.isGreeter || !Main.sessionMode.hasWindows || Main.modalCount > 1)
            return false;
        // While the overview closes, a window may already have the focus: name neither.
        if (Main.overview.visible)
            return Main.overview.visibleTarget;
        // ArcMenu, which can take over the Super key.
        const menus = Main.extensionManager?.lookup('arcmenu@arcmenu.com')?.stateObj?.menuControllers;
        return menus?.some(menu => menu.menuButton?.isOpen || menu._runnerMenu?.isOpen) ?? false;
    }
    // Before that letter, pass shortcuts on, so that the switching key works. Never what is typed.
    _shortcut(event) {
        const type = event.type(), release = type === Clutter.EventType.KEY_RELEASE;
        if ((release || type === Clutter.EventType.KEY_PRESS) && this._searching() &&
            !(global.stage.get_key_focus() instanceof Clutter.Text) && isShortcut(event.get_key_symbol(), event.get_state())) {
            Gio.DBus.session.call('org.openkey.IBus', '/controller', 'org.openkey.IBus.Controller1', 'SearchKey',
                new GLib.Variant('(uub)', [event.get_key_symbol(), event.get_state(), release]), null,
                Gio.DBusCallFlags.NO_AUTO_START, 500, null, (bus, result) => {
                    try { bus.call_finish(result); } catch { /* another edition of OpenKey, or none */ }
                });
        }
        return Clutter.EVENT_PROPAGATE;
    }
    _refresh(emit) {
        const unavailable = Main.sessionMode.isLocked || Main.sessionMode.isGreeter || !Main.sessionMode.hasWindows;
        if (this._searching()) {
            if (this._state.update(OVERVIEW_ID, Main.overview) && emit)
                this._object?.emit_signal('Changed', null);
            return;
        }
        const blocked = unavailable || Main.overview.visible || Main.modalCount > 0;
        const window = blocked ? null : global.display.focus_window;
        const app = window ? Shell.WindowTracker.get_default().get_window_app(window) : null;
        if (this._state.update(app?.get_id() ?? '', window, blocked) && emit)
            this._object?.emit_signal('Changed', null);
    }
    GetFocus() {
        // Re-read at request time. Do not recursively invalidate this request
        // with a Changed signal caused by its own refresh.
        this._refresh(false);
        return this._state.snapshot();
    }
    disable() {
        for (const [object, signal] of this._signals ?? [])
            object.disconnect(signal);
        this._signals = [];
        this._object?.emit_signal('Changed', null);
        this._object?.unexport();
        this._object = null;
        this._state = null;
    }
}
