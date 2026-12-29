// swift tools/qr_svg.swift wifi SSID PASSWORD > out.svg
// swift tools/qr_svg.swift url URL > out.svg
// macOS only (Core Image).
import CoreImage
import Foundation

func fail(_ m: String) -> Never { FileHandle.standardError.write((m + "\n").data(using: .utf8)!); exit(1) }

// Special in the WIFI: syntax.
func esc(_ s: String) -> String {
  let special: Set<Character> = ["\\", ";", ",", ":", "\""]
  var o = ""
  for c in s {
    if special.contains(c) { o.append("\\") }
    o.append(c)
  }
  return o
}

let args = CommandLine.arguments
let payload: String
if args.count == 4 && args[1] == "wifi" {
  payload = "WIFI:T:WPA;S:\(esc(args[2]));P:\(esc(args[3]));;"
} else if args.count == 3 && args[1] == "url" {
  payload = args[2]
} else {
  fail("usage: qr_svg.swift wifi SSID PASSWORD | qr_svg.swift url URL")
}

let f = CIFilter(name: "CIQRCodeGenerator")!
f.setValue(payload.data(using: .utf8), forKey: "inputMessage")
f.setValue("M", forKey: "inputCorrectionLevel")
let img = f.outputImage!
let ext = img.extent
let n = Int(ext.width)   // one pixel per module

var px = [UInt8](repeating: 0, count: n * n * 4)
let ctx = CIContext()
ctx.render(img, toBitmap: &px, rowBytes: n * 4, bounds: ext, format: .RGBA8, colorSpace: CGColorSpaceCreateDeviceRGB())

// One rectangle per run of dark modules
var d = ""
for y in 0..<n {
  var x = 0
  while x < n {
    if px[(y * n + x) * 4] < 128 {
      let start = x
      while x < n && px[(y * n + x) * 4] < 128 { x += 1 }
      d += "M\(start) \(y)h\(x - start)v1h-\(x - start)z"
    } else { x += 1 }
  }
}
// Core Image leaves one module of margin; the standard asks for four.
let q = 3, m = n + 2 * q
print("""
<svg xmlns="http://www.w3.org/2000/svg" viewBox="-\(q) -\(q) \(m) \(m)" shape-rendering="crispEdges">
<rect x="-\(q)" y="-\(q)" width="\(m)" height="\(m)" fill="#fff"/>
<path fill="#16211f" d="\(d)"/>
</svg>
""")
