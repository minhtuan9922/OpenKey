import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import {XML} from '../tools/gnome-app-identity/protocol.js';
import {FocusState, OVERVIEW_ID, isShortcut, validAppId} from '../tools/gnome-app-identity/focusState.js';
for (const id of ['', 'window:12', '../chrome.desktop', 'gnome-shell', 'a.desktop' + String.fromCharCode(10), 'x'.repeat(121) + '.desktop'])
    assert.equal(validAppId(id), false);
assert.equal(validAppId('google-chrome.desktop'), true);
assert.equal(validAppId(OVERVIEW_ID), true);
const state = new FocusState('session');
const first = {}, second = {};
assert.equal(state.update('google-chrome.desktop', first), true);
const serial = state.serial;
assert.equal(state.update('google-chrome.desktop', first), false);
assert.equal(state.serial, serial);
assert.equal(state.update('google-chrome.desktop', second), true);
state.update('code.desktop', second, true);
assert.equal(state.appId, '');
assert.equal(state.window, null);
state.serial = 0xffffffff;
state.update('code.desktop', first);
assert.equal(state.serial, 1);

class Signals {
    next = 1; handlers = new Map();
    connect(signal, callback) { const id = this.next++; this.handlers.set(id, {signal, callback}); return id; }
    disconnect(id) { assert(this.handlers.delete(id)); }
    fire(signal, ...args) { for (const handler of this.handlers.values()) if (handler.signal === signal) handler.callback(this, ...args); }
}
const display = new Signals();
display.focus_window = first;
const mode = new Signals();
Object.assign(mode, {currentMode: 'ubuntu', isLocked: false, isGreeter: false, hasWindows: true});
const overview = new Signals(); overview.visible = overview.visibleTarget = false;
const stage = new Signals(), arcMenu = {menuButton: {isOpen: false}};
const arcMenuExtension = {stateObj: {menuControllers: [arcMenu]}};
class Text {}
const sent = [];
let exported = 0, unexported = 0, changed = 0;
const source = fs.readFileSync(new URL('../tools/gnome-app-identity/extension.js', import.meta.url), 'utf8')
    .replace(/^import .*;\n/gm, '').replace('export default class', 'globalThis.TestExtension = class');
const sandbox = {
    Clutter: {Text, EventType: {KEY_PRESS: 1, KEY_RELEASE: 2}, EVENT_PROPAGATE: false},
    Gio: {DBusCallFlags: {NO_AUTO_START: 1}, DBus: {session: {call(...args) { sent.push([args[3], ...args[4].value]); }}}, DBusExportedObject: {wrapJSObject(xml) {
        assert(xml.includes('GetFocus')); assert(xml.includes('type="u"'));
        return {export() { exported++; }, unexport() { unexported++; }, emit_signal() { changed++; }};
    }}},
    GLib: {Variant: class { constructor(type, value) { this.value = value; } }, uuid_string_random: () => '12345678-1234-1234-1234-123456789abc'},
    Shell: {WindowTracker: {get_default: () => ({get_window_app: () => ({get_id: () => 'code.desktop'})})}},
    Extension: class {}, Main: {sessionMode: mode, overview, modalCount: 0,
        extensionManager: {lookup: id => id === 'arcmenu@arcmenu.com' ? arcMenuExtension : undefined}},
    global: {display, stage}, FocusState, OVERVIEW_ID, XML, isShortcut,
};
vm.runInNewContext(source, sandbox);
const extension = new sandbox.TestExtension(); extension.enable();
assert.equal(exported, 1);
assert.equal(extension.GetFocus()[0], 'code.desktop');
let before = changed;
overview.visible = overview.visibleTarget = true; overview.fire('showing');
assert.equal(changed, ++before);
const [shown, , shownSerial] = extension.GetFocus();
assert.equal(shown, OVERVIEW_ID);
sandbox.Main.modalCount = 1; // the overview's own grab
assert.equal(extension.GetFocus()[0], OVERVIEW_ID);
assert.equal(extension.GetFocus()[2], shownSerial);
sandbox.Main.modalCount = 2; // a dialog above it
assert.equal(extension.GetFocus()[0], '');
sandbox.Main.modalCount = 1;
mode.isLocked = true;
assert.equal(extension.GetFocus()[0], '');
mode.isLocked = false;
assert.equal(extension.GetFocus()[0], OVERVIEW_ID);
before = changed;
overview.visibleTarget = false; overview.fire('hiding'); // still visible, a window may have the focus
assert.equal(changed, before + 1);
assert.equal(extension.GetFocus()[0], '');
sandbox.Main.modalCount = 0;
overview.visible = false; overview.fire('hidden');
assert.equal(extension.GetFocus()[0], 'code.desktop');
before = changed;
stage.fire('notify::key-focus'); // nothing opened
assert.equal(changed, before);
arcMenu.menuButton.isOpen = true; sandbox.Main.modalCount = 1; stage.fire('notify::key-focus');
assert.equal(changed, ++before);
assert.equal(extension.GetFocus()[0], OVERVIEW_ID);
stage.fire('notify::key-focus'); // moving inside the menu
assert.equal(changed, before);
arcMenu.menuButton.isOpen = false; sandbox.Main.modalCount = 0; stage.fire('notify::key-focus');
assert.equal(changed, ++before);
assert.equal(extension.GetFocus()[0], 'code.desktop');
arcMenuExtension.stateObj = undefined; // disabled
assert.equal(extension.GetFocus()[0], 'code.desktop');
mode.isLocked = true; mode.fire('updated');
assert.equal(extension.GetFocus()[0], '');
mode.isLocked = false; mode.fire('updated');
sandbox.Main.modalCount = 1;
assert.equal(extension.GetFocus()[0], '');
sandbox.Main.modalCount = 0;
assert.equal(extension.GetFocus()[0], 'code.desktop');
assert(changed > 0);
// Shortcuts reach OpenKey from the empty search field; letters never do.
const press = (keyval, state = 0, type = 1) =>
    stage.fire('captured-event', {type: () => type, get_key_symbol: () => keyval, get_state: () => state});
stage.get_key_focus = () => null;
press(0xffe1, 4); // over a window
assert.equal(sent.length, 0);
overview.visible = overview.visibleTarget = true; sandbox.Main.modalCount = 1;
press(0xffe1, 4); press(0xffe1, 5, 2); press(0x20, 4);
assert.deepEqual(sent.map(row => [...row]), [['SearchKey', 0xffe1, 4, false], ['SearchKey', 0xffe1, 5, true], ['SearchKey', 0x20, 4, false]]);
press(0x61); press(0x41, 1); press(0xffb1); press(0x1ea1); // a A, keypad 1, a letter with a tone
press(0x20, 4, 3); // not a key event
stage.get_key_focus = () => new Text(); press(0x20, 4); // the input method sees it itself
mode.isLocked = true; stage.get_key_focus = () => null; press(0x20, 4); mode.isLocked = false;
assert.equal(sent.length, 3);
overview.visible = overview.visibleTarget = false; sandbox.Main.modalCount = 0;
extension.disable();
assert.equal(unexported, 1);
assert.equal(display.handlers.size + stage.handlers.size + mode.handlers.size + overview.handlers.size, 0);
console.log('GNOME metadata state, focus/window identity, lock/overview/modal and extension lifecycle passed');
