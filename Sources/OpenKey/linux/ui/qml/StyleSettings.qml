import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Pane {
    id: card
    objectName: "inputStyleSettings"
    required property var uiPalette
    property var controller: null
    readonly property bool ready: controller !== null && controller.ready
    readonly property bool busy: controller !== null && controller.busy
    readonly property string result: controller !== null ? controller.result : "offline"
    readonly property string runtimeStyle: controller !== null ? controller.runtimeStyle : ""
    readonly property string requestedStyle: picker.currentIndex === 3 ? "NativeDirect" :
        picker.currentIndex === 2 ? "CommitOnly" :
        picker.currentIndex === 1 ? "Direct" : "Preedit"
    function styleLabel(style) {
        return style === "NativeDirect" ? "Gõ trực tiếp, không ô nổi (NativeDirect, thử nghiệm)" :
            style === "CommitOnly" ? "Gửi cả từ, không preedit trong ô nhập (CommitOnly)" :
            style === "Direct" ? "Không gạch chân (Direct)" : "Có gạch chân (Preedit)"
    }
    ConfigFeedback { id: statusFeedback; framework: card.uiPalette.framework; result: card.result }
    readonly property string feedback: statusFeedback.text
    function syncPicker() {
        if (!picker) return
        if (controller !== null && controller.ready)
            picker.currentIndex = controller.runtimeStyle === "NativeDirect" ? 3 :
                controller.runtimeStyle === "CommitOnly" ? 2 :
                controller.runtimeStyle === "Direct" ? 1 : 0
        else if (controller === null || !controller.busy)
            picker.currentIndex = -1
    }
    Component.onCompleted: syncPicker()
    onControllerChanged: syncPicker()
    Connections {
        target: card.controller
        function onChanged() { card.syncPicker() }
    }
    padding: uiPalette.cardPadding
    background: Rectangle { color: card.uiPalette.card; radius: card.uiPalette.radius; border.color: card.uiPalette.stroke }
    contentItem: ColumnLayout {
        spacing: 12
        Label {
            text: "Chế độ gõ — cấu hình runtime"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: card.uiPalette.headingSize
            font.weight: Font.DemiBold
            color: card.uiPalette.text
        }
        Label {
            objectName: "inputStyleRuntimeLabel"
            text: card.runtimeStyle.length > 0 ?
                "Runtime: " + card.styleLabel(card.runtimeStyle) :
                "Runtime: chưa xác định"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: card.uiPalette.muted
            font.pixelSize: card.uiPalette.bodySize
        }
        SettingsComboBox {
            id: picker
            uiPalette: card.uiPalette
            objectName: "inputStylePicker"
            Layout.fillWidth: true
            model: card.controller !== null && card.controller.nativeDirectSupported ?
                [card.styleLabel("Preedit"), card.styleLabel("Direct"), card.styleLabel("CommitOnly"), card.styleLabel("NativeDirect")] :
                card.controller !== null && card.controller.commitOnlySupported ?
                [card.styleLabel("Preedit"), card.styleLabel("Direct"), card.styleLabel("CommitOnly")] :
                card.uiPalette.ibus && !(card.controller !== null && card.controller.directSupported) ? [card.styleLabel("Preedit")] :
                [card.styleLabel("Preedit"), card.styleLabel("Direct")]
            currentIndex: -1
            // Replacing the supported-mode list resets ComboBox's index after
            // controller.changed; restore runtime selection after that reset.
            onModelChanged: Qt.callLater(card.syncPicker)
            displayText: currentIndex < 0 ? "Chưa đọc được chế độ runtime" : currentText
            enabled: card.ready && !card.busy
            opacity: enabled ? 1 : 0.65
            Accessible.name: "Chế độ gõ"
            background: Rectangle {
                implicitHeight: 40
                radius: 5
                color: card.uiPalette.card
                border.width: picker.visualFocus ? 2 : 1
                border.color: picker.visualFocus ? card.uiPalette.accent : card.uiPalette.stroke
            }
        }
        RowLayout {
            spacing: 12
            SettingsButton {
                uiPalette: card.uiPalette
                primary: true
                objectName: "applyInputStyle"
                text: "Áp dụng"
                enabled: card.ready && !card.busy && picker.currentIndex >= 0 && card.requestedStyle !== card.runtimeStyle
                onClicked: card.controller.apply(card.requestedStyle)
            }
            SettingsButton {
                uiPalette: card.uiPalette
                objectName: "reloadInputStyle"
                text: "Đọc lại"
                enabled: card.controller !== null && !card.busy
                onClicked: card.controller.reload()
            }
            BusyIndicator { running: card.busy; visible: running; implicitWidth: 24; implicitHeight: 24 }
        }
        Label {
            objectName: "inputStyleFeedback"
            Layout.fillWidth: true
            text: card.feedback
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: card.uiPalette.muted
            font.pixelSize: card.uiPalette.bodySize
            Accessible.name: text
        }
        Label {
            Layout.fillWidth: true
            text: (card.uiPalette.ibus ? "Có gạch chân (Preedit): từ đang gõ được gạch chân và gửi vào ứng dụng khi kết thúc từ. Không gạch chân (Direct, thử nghiệm): chữ vào thẳng ứng dụng và được sửa ngay khi thêm dấu. Trên GNOME cần extension OpenKey Application Identity. Ô nhập không hỗ trợ sửa chữ vẫn dùng gạch chân." :
                "Chọn chế độ rồi nhấn Áp dụng khi đã gõ xong từ. Telex/VNI dùng chung thiết lập.\n\nNativeDirect (thử nghiệm): chữ hiện ngay, không ô nổi. Chỉ sửa dấu khi ứng dụng xác nhận đúng nội dung và con trỏ. Thiếu hỗ trợ hoặc chậm xác nhận thì phần còn lại của từ giữ nguyên phím gõ; thử lại từ tiếp theo sau Space. Terminal VS Code/Cursor và Ptyxis/GNOME Terminal sửa dấu bằng DEL (TerminalDeleteFix trong fcitx5-configtool, mặc định bật). Chưa nghiệm thu desktop.\n\nCommitOnly: xem từ đang gõ trong bảng bộ gõ; kết thúc từ mới gửi vào ứng dụng. Gợi ý code không nhận chữ trong lúc soạn. Direct có thể fallback Preedit tùy ứng dụng.")
            wrapMode: Text.Wrap
            color: card.uiPalette.muted
            font.pixelSize: card.uiPalette.smallSize
        }
    }
}
