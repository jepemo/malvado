import CoreGraphics
import Foundation

// Print the on-screen window owned by a watched host. X11 tests use xdotool
// instead; Windows tests use EnumWindows. CoreGraphics IDs identify the native
// window independently of the fixture's process and geometry checks.
if CommandLine.arguments.count != 2, let _ = CommandLine.arguments.first {
    fputs("usage: watch-window-probe PID\n", stderr)
    exit(2)
}
let pid = pid_t(CommandLine.arguments[1])!
let options: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
guard let raw = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] else {
    exit(1)
}
for window in raw {
    guard let owner = window[kCGWindowOwnerPID as String] as? NSNumber,
          owner.int32Value == pid,
          let number = window[kCGWindowNumber as String] as? NSNumber,
          let bounds = window[kCGWindowBounds as String] as? [String: Any],
          let x = bounds["X"] as? NSNumber,
          let y = bounds["Y"] as? NSNumber,
          let width = bounds["Width"] as? NSNumber,
          let height = bounds["Height"] as? NSNumber else { continue }
    let layer = window[kCGWindowLayer as String] as? NSNumber
    let alpha = window[kCGWindowAlpha as String] as? NSNumber
    let title = window[kCGWindowName as String] as? String
    print("\(number.uint64Value) \(x.doubleValue) \(y.doubleValue) \(width.doubleValue) \(height.doubleValue)"
        + " layer=\(layer?.stringValue ?? "?") alpha=\(alpha?.stringValue ?? "?")"
        + " title=\(String(reflecting: title ?? ""))")
}
