// What the app says to people. The prototype's: with the first version these words come from the .ftl files, as the
// computer's do (docs/design/mobile.md "文字").
import Foundation

enum Words {
    private static let zh = Locale.preferredLanguages.first?.hasPrefix("zh") ?? false
    private static func w(_ en: String, _ cn: String) -> String { zh ? cn : en }
    static let address = w("Address", "地址"), addressHint = w("192.168.1.2:7200", "192.168.1.2:7200")
    static let key = w("Direct key", "直连密钥"), password = w("Access password (if it has one)", "访问密码（没设就不填）")
    static let connect = w("Connect", "连接"), direct = w("Direct connection", "直连")
    static let directNote = w("Both are on the computer's YRemote, on the page of this computer.", "在电脑上的 YRemote 里打开“本机”页，可以看到地址和密钥。")
    static let badAddress = w("Type the address as 192.168.1.2:7200.", "地址要写成 192.168.1.2:7200 这样。")
    static let states = [w("Connecting…", "正在连接…"), w("Waiting for the other computer…", "等对方的电脑同意…"), "", w("Refused", "被拒绝"), w("Ended", "已断开")]
    static let keyboard = w("Keyboard", "键盘"), pad = w("Touch like a trackpad", "触控板模式"), touch = w("Touch the screen directly", "直接触摸")
    static let paste = w("Send the clipboard", "发送剪贴板"), figures = w("Figures", "显示数据"), leave = w("Disconnect", "断开"), whole = w("Whole screen", "恢复原大小")
    static func display(_ i: Int) -> String { w("Display \(i + 1)", "显示屏 \(i + 1)") }
}
