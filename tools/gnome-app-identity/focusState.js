// Pure metadata state, shared with the headless tests. No window titles/PIDs.
export function validAppId(id) {
    return typeof id === 'string' && id.length <= 120 && !/[^A-Za-z0-9_.-]/.test(id) &&
        /^[A-Za-z0-9_-][A-Za-z0-9_.-]*\.desktop$/.test(id);
}
// The search field of the Super key (overview or ArcMenu) has no window or desktop file.
export const OVERVIEW_ID = 'org.gnome.Shell.Overview.desktop';
// A key that types nothing: a modifier, a function key, or any key held with Control, Alt or Super.
export function isShortcut(keyval, state) {
    const held = 4 | 8 | 64 | 1 << 26; // Control, Alt, Super (Mod4 and virtual)
    const keypad = keyval >= 0xffaa && keyval <= 0xffbd; // digits and operators
    return (keyval >= 0xfe00 && keyval <= 0xffff && !keypad) || keyval === 0x20 || (state & held) !== 0;
}
export class FocusState {
    constructor(session) {
        this.session = session;
        this.serial = 1;
        this.appId = '';
        this.window = null;
    }
    update(appId, window, blocked = false) {
        const id = !blocked && validAppId(appId) ? appId : '';
        const target = blocked ? null : window;
        if (id === this.appId && target === this.window)
            return false;
        this.appId = id;
        this.window = target;
        this.serial = this.serial === 0xffffffff ? 1 : this.serial + 1;
        return true;
    }
    snapshot() { return [this.appId, this.session, this.serial]; }
}
