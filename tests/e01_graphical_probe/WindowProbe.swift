import AppKit
import CoreGraphics
import Darwin
import Foundation

while true {
    let windows = CGWindowListCopyWindowInfo(.optionOnScreenOnly, kCGNullWindowID) as? [[String: Any]] ?? []
    let games = windows.filter {
        ($0[kCGWindowLayer as String] as? Int) == 0 &&
        ($0[kCGWindowOwnerName as String] as? String ?? "").lowercased().contains("malvado")
    }.map { w -> [String: Any] in
        ["pid": w[kCGWindowOwnerPID as String]!, "id": w[kCGWindowNumber as String]!, "bounds": w[kCGWindowBounds as String]!]
    }
    let front = NSWorkspace.shared.frontmostApplication
    let data: [String: Any] = ["windows": games, "front": front?.localizedName ?? "", "front_pid": front?.processIdentifier ?? 0]
    if let encoded = try? JSONSerialization.data(withJSONObject: data), let line = String(data: encoded, encoding: .utf8) {
        print(line)
        fflush(stdout)
    }
    usleep(20_000)
}
