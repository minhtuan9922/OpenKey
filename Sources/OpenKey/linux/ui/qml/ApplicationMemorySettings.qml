import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Templates as T

Pane {
    id: card
    objectName: "applicationMemorySettings"
    required property var uiPalette
    property var controller: null
    // Optional: supplies the current input method for "Nhớ ứng dụng này".
    property var inputMethods: null
    property string pendingAction: ""   // remove | update | remember | undo | bulk, until the write is confirmed
    property var pendingEntry: null
    property var undoEntry: null
    property string notice: ""
    property bool helpOpen: false
    readonly property int maxApplications: 128
    readonly property var methods: ["keyboard-us", "openkey-telex", "openkey-vni", "openkey-simple-telex1", "openkey-simple-telex2"]
    readonly property var methodLabels: ["English (US)", "Telex", "VNI", "Simple Telex 1", "Simple Telex 2"]
    readonly property var allEntries: controller !== null && controller.ready ? controller.entries : []
    readonly property var shownEntries: filterEntries(allEntries, searchField.text, filterBox.currentIndex)
    readonly property int missingCount: allEntries.filter(entry => entry.missing === true).length
    readonly property bool connected: controller !== null && controller.ready && !controller.busy
    readonly property string focusedApplication: controller !== null && controller.ready ? controller.currentApplication : ""
    readonly property string currentMethod: inputMethods !== null && inputMethods.ready ? inputMethods.current : ""
    readonly property var focusedEntry: allEntries.find(entry => entry.application === focusedApplication) || null
    readonly property bool canRememberFocused: connected && focusedApplication.length > 0 &&
        focusedApplication.indexOf("org.openkey.Settings") < 0 && methods.indexOf(currentMethod) >= 0 &&
        (focusedEntry !== null ? focusedEntry.method !== currentMethod : allEntries.length < maxApplications)
    function label(method) { return methodLabels[methods.indexOf(method)] || method }
    function fold(text) {
        let key = String(text).toLowerCase()
        if (typeof key.normalize === "function") key = key.normalize("NFD").replace(/[\u0300-\u036f]/g, "")
        return key.replace(/\u0111/g, "d")
    }
    function shortId(application) { return application.replace(/^gnome:/, "").replace(/\.desktop$/, "") }
    function filterEntries(entries, query, methodFilter) {
        const needle = fold(query.trim())
        return entries.filter(entry => (methodFilter <= 0 || entry.method === methods[methodFilter - 1]) &&
            (needle.length === 0 || fold((entry.name || "") + " " + (entry.identifier || shortId(entry.application))).indexOf(needle) >= 0))
    }
    function displayName(application) {
        const entry = allEntries.find(item => item.application === application)
        return entry !== undefined && entry.name ? entry.name : shortId(application)
    }
    function reload() { if (controller !== null && !controller.busy) controller.reload() }
    function begin(action, entry) {
        pendingAction = action; pendingEntry = entry; notice = ""; undoEntry = null; noticeTimer.stop()
    }
    function say(text, undo) {
        notice = text; undoEntry = undo || null; noticeTimer.restart()
    }
    onVisibleChanged: { if (visible) reload() }
    Component.onCompleted: { if (visible) reload() }
    Timer {
        interval: 2000; repeat: true
        running: card.visible && card.controller !== null && !card.controller.backupPreviewReady && (card.controller.result === "loaded" || card.controller.result === "offline")
        onTriggered: card.controller.refresh()
    }
    Timer { id: noticeTimer; interval: 8000; onTriggered: { card.notice = ""; card.undoEntry = null } }
    Connections {
        target: card.controller
        function onChanged() {
            if (card.controller === null || card.pendingAction === "" || card.controller.result === "applying") return
            const action = card.pendingAction, entry = card.pendingEntry, result = card.controller.result
            card.pendingAction = ""; card.pendingEntry = null
            if (result === "confirmed") {
                const name = entry !== null && entry.application ? card.displayName(entry.application) : ""
                card.say(action === "remove" ? "Đã xóa " + name + "." : action === "undo" ? "Đã khôi phục " + name + "." :
                    action === "bulk" ? "Đã xóa các mục đã chọn." : "Đã lưu.", action === "remove" ? entry : null)
                Qt.callLater(card.reload) // A confirmed write ends polling; resume it.
            } else if (result === "conflict") {
                card.say("Danh sách đã thay đổi ở nơi khác; đã đọc lại, hãy thử lại.")
                Qt.callLater(card.reload)
            }
        }
    }
    padding: 20
    background: Rectangle { color: card.uiPalette.card; radius: card.uiPalette.radius; border.color: card.uiPalette.stroke }
    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            Label { Layout.fillWidth: true; text: "Bộ gõ đã nhớ theo ứng dụng"; color: card.uiPalette.text; font.pixelSize: 20; font.bold: true; elide: Text.ElideRight }
            SettingsIconButton {
                objectName: "applicationMemoryHelp"
                uiPalette: card.uiPalette; symbol: "help"; tip: "Giải thích"
                checkable: true; checked: card.helpOpen
                onToggled: card.helpOpen = checked
            }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: card.uiPalette.muted
            text: "Thay đổi có hiệu lực khi quay lại ứng dụng."
        }
        Rectangle {
            objectName: "applicationMemoryHelpPanel"
            visible: card.helpOpen
            Layout.fillWidth: true
            implicitHeight: helpText.implicitHeight + 24
            radius: 6; color: card.uiPalette.page; border.color: card.uiPalette.stroke
            Label {
                id: helpText
                anchors.fill: parent; anchors.margins: 12
                wrapMode: Text.Wrap; color: card.uiPalette.muted
                text: "Đổi bộ gõ ngay trên từng dòng; việc này chỉ sửa danh sách đã nhớ, không đổi bộ gõ đang dùng. Nếu vẫn bật ghi nhớ, mục đã xóa có thể được tự nhớ lại ở lần dùng tiếp theo.\n\n" +
                    "Tên và biểu tượng lấy từ file .desktop của ứng dụng. Dấu ⚠ nghĩa là không còn file .desktop (đã gỡ cài đặt); có thể xóa hàng loạt bên dưới. Định danh nhỏ bên dưới tên là ID chính xác đang lưu.\n\n" +
                    "Trạng thái GNOME là lần quan sát gần nhất, không phải kiểm tra kết nối liên tục. Khi cửa sổ cài đặt có focus, định danh có thể là chính OpenKey Settings. Ô nhạy cảm hoặc focus chưa xác nhận không hiển thị định danh. Nút Nhớ ứng dụng này gán bộ gõ đang dùng cho ứng dụng đang nhận diện."
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            Rectangle {
                objectName: "memoryIdentityDot"
                implicitWidth: 10; implicitHeight: 10; radius: 5
                readonly property string status: card.controller === null ? "unavailable" : card.controller.identityStatus
                color: status === "connected" ? "#2e9e4f" : status === "waiting" || status === "not-observed" ? "#d9a400" :
                    status === "disabled" ? card.uiPalette.muted : "#d13438"
            }
            Label {
                objectName: "memoryIdentityStatus"
                color: card.uiPalette.text
                text: "GNOME: " + (card.controller === null ? "chưa kết nối" :
                    ({disabled: "đang tắt chức năng", "not-observed": "chưa kiểm tra", waiting: "chờ xác nhận focus", connected: "đã kết nối", unavailable: "chưa kết nối được extension"}[card.controller.identityStatus] || "chưa xác định"))
            }
            Label {
                objectName: "memoryCurrentApplication"
                Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; color: card.uiPalette.text
                text: "· Đang nhận diện: " + (card.focusedApplication.length > 0 ? card.displayName(card.focusedApplication) : "chưa có định danh được xác nhận")
            }
            SettingsButton {
                objectName: "rememberFocusedApplication"
                Layout.fillWidth: false
                Layout.minimumWidth: implicitWidth
                Layout.preferredWidth: implicitWidth
                uiPalette: card.uiPalette; text: "Nhớ ứng dụng này"; enabled: card.canRememberFocused
                ToolTip.visible: hovered && card.canRememberFocused
                ToolTip.text: "Gán " + card.label(card.currentMethod) + " cho " + card.displayName(card.focusedApplication)
                onClicked: { card.begin("remember", {application: card.focusedApplication}); card.controller.remember(card.focusedApplication, card.currentMethod) }
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            SettingsTextField {
                id: searchField; objectName: "memorySearch"
                Layout.fillWidth: true; uiPalette: card.uiPalette
                placeholderText: "Tìm ứng dụng…"
                Accessible.name: "Tìm ứng dụng theo tên hoặc định danh"
            }
            SettingsComboBox {
                id: filterBox; objectName: "memoryMethodFilter"
                Layout.preferredWidth: 180; uiPalette: card.uiPalette
                model: ["Tất cả bộ gõ"].concat(card.methodLabels)
                Accessible.name: "Lọc theo bộ gõ"
            }
            Label {
                objectName: "memoryCount"
                color: card.uiPalette.muted
                visible: card.controller !== null && card.controller.ready
                text: (card.shownEntries.length !== card.allEntries.length ? card.shownEntries.length + " trong " : "") + card.allEntries.length + "/" + card.maxApplications
            }
            SettingsIconButton {
                objectName: "reloadApplicationMemory"
                uiPalette: card.uiPalette; symbol: "refresh"; tip: "Đọc lại danh sách và trạng thái"
                enabled: card.controller !== null && !card.controller.busy
                onClicked: card.reload()
            }
        }
        RowLayout {
            objectName: "applicationMemoryNotice"
            visible: card.notice.length > 0
            Layout.fillWidth: true; spacing: 8
            Label { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: card.uiPalette.text; text: card.notice }
            SettingsButton {
                objectName: "undoRemoveApplication"
                visible: card.undoEntry !== null
                uiPalette: card.uiPalette; text: "Hoàn tác"; enabled: card.connected
                onClicked: {
                    const entry = card.undoEntry
                    card.begin("undo", entry)
                    card.controller.remember(entry.application, entry.method)
                }
            }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: card.uiPalette.muted
            visible: card.controller === null || !card.controller.ready || card.allEntries.length === 0 || card.shownEntries.length === 0
            text: card.controller === null || !card.controller.ready ? "Cần addon hỗ trợ quản lý bộ gõ theo ứng dụng (alpha.53 trở lên)." :
                card.allEntries.length === 0 ? "Chưa có ứng dụng nào được nhớ. Bật ghi nhớ ở trên, chuyển sang ứng dụng và chọn bộ gõ." : "Không có ứng dụng nào khớp."
        }
        Rectangle {
            visible: card.shownEntries.length > 0
            Layout.fillWidth: true
            implicitHeight: table.implicitHeight
            radius: 6; color: "transparent"; border.color: card.uiPalette.stroke; clip: true
            ColumnLayout {
                id: table
                width: parent.width; spacing: 0
                RowLayout {
                    Layout.fillWidth: true; Layout.margins: 8; Layout.leftMargin: 12; Layout.rightMargin: 12; spacing: 12
                    Label { Layout.fillWidth: true; Layout.leftMargin: 44; text: "Ứng dụng"; color: card.uiPalette.muted; font.pixelSize: card.uiPalette.smallSize }
                    Label { Layout.preferredWidth: 180; text: "Bộ gõ"; color: card.uiPalette.muted; font.pixelSize: card.uiPalette.smallSize }
                    Item { implicitWidth: 36 }
                }
                Repeater {
                    model: card.shownEntries
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property string title: modelData.name || card.shortId(modelData.application)
                        readonly property string identifier: modelData.identifier || card.shortId(modelData.application)
                        Layout.fillWidth: true
                        implicitHeight: rowLayout.implicitHeight + 16
                        color: rowHover.hovered ? card.uiPalette.hover : "transparent"
                        HoverHandler { id: rowHover }
                        Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: card.uiPalette.stroke }
                        RowLayout {
                            id: rowLayout
                            anchors.fill: parent; anchors.margins: 8; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                            Item {
                                implicitWidth: 32; implicitHeight: 32
                                Image {
                                    anchors.fill: parent
                                    visible: (row.modelData.icon || "").length > 0
                                    source: visible ? "image://appicon/" + encodeURIComponent(row.modelData.icon) : ""
                                    sourceSize: Qt.size(64, 64); fillMode: Image.PreserveAspectFit; asynchronous: true
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    visible: (row.modelData.icon || "").length === 0
                                    radius: 6; color: card.uiPalette.selected
                                    Label { anchors.centerIn: parent; text: row.title.charAt(0).toUpperCase(); color: card.uiPalette.accent; font.bold: true }
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true; spacing: 0
                                Label {
                                    objectName: "rememberedApplicationName"
                                    Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; color: card.uiPalette.text
                                    text: row.title + (row.modelData.missing === true ? "  ⚠ không còn cài đặt" : "")
                                }
                                Label {
                                    objectName: "rememberedApplicationId"
                                    Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText
                                    color: row.modelData.missing === true ? "#d9a400" : card.uiPalette.muted
                                    font.pixelSize: card.uiPalette.smallSize
                                    text: row.identifier
                                }
                            }
                            SettingsComboBox {
                                objectName: "rememberedMethodPicker"
                                Layout.preferredWidth: 180
                                uiPalette: card.uiPalette; model: card.methodLabels
                                enabled: card.connected
                                currentIndex: card.methods.indexOf(row.modelData.method)
                                Accessible.name: "Bộ gõ nhớ cho " + row.title
                                onActivated: index => {
                                    const method = card.methods[index]
                                    // Show only stored state: snap back until the write is confirmed.
                                    currentIndex = Qt.binding(() => card.methods.indexOf(row.modelData.method))
                                    if (method === row.modelData.method) return
                                    card.begin("update", row.modelData)
                                    card.controller.update(row.modelData.application, row.modelData.method, method)
                                }
                            }
                            SettingsIconButton {
                                objectName: "deleteRememberedApplication"
                                uiPalette: card.uiPalette; symbol: "trash"; tip: "Xóa " + row.title; enabled: card.connected
                                onClicked: { card.begin("remove", row.modelData); card.controller.remove(row.modelData.application, row.modelData.method) }
                            }
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            visible: card.controller !== null && card.controller.ready && card.allEntries.length > 0
            Item { Layout.fillWidth: true }
            SettingsButton {
                objectName: "removeMissingApplications"
                uiPalette: card.uiPalette; text: "Xóa mục không còn cài" + (card.missingCount > 0 ? " (" + card.missingCount + ")" : "")
                enabled: card.connected && card.missingCount > 0
                onClicked: { card.begin("bulk", null); card.controller.removeMissing() }
            }
            SettingsButton {
                objectName: "removeAllApplications"
                uiPalette: card.uiPalette; text: "Xóa tất cả…"; enabled: card.connected
                onClicked: clearDialog.open()
            }
        }
        Dialog {
            id: clearDialog; objectName: "clearApplicationMemoryDialog"
            parent: T.Overlay.overlay
            anchors.centerIn: parent
            modal: true; title: "Xóa tất cả bộ gõ đã nhớ?"
            standardButtons: Dialog.Cancel | Dialog.Ok
            Label {
                width: 360; wrapMode: Text.Wrap
                text: "Xóa " + card.allEntries.length + " ứng dụng đã nhớ. Nếu vẫn bật ghi nhớ, ứng dụng sẽ được nhớ lại khi bạn dùng tiếp. Không thể hoàn tác."
            }
            onAccepted: { card.begin("bulk", null); card.controller.removeAll() }
        }
        Label {
            objectName: "applicationMemoryFeedback"
            visible: text.length > 0
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: card.uiPalette.muted
            text: card.controller === null || card.notice.length > 0 ? "" :
                card.controller.result === "full" ? "Đã đủ " + card.maxApplications + " ứng dụng. Xóa bớt trước khi thêm." :
                ["loaded", "confirmed", "applying", "loading"].indexOf(card.controller.result) >= 0 ? "" : feedback.text
        }
        ConfigFeedback { id: feedback; framework: card.uiPalette.framework; result: card.controller !== null ? card.controller.result : "offline" }
    }
}
