// swift-tools-version:5.3

import Foundation
import PackageDescription

var sources = ["src/parser.c"]
if FileManager.default.fileExists(atPath: "src/scanner.c") {
    sources.append("src/scanner.c")
}

let package = Package(
    name: "TreeSitterYamlscript",
    products: [
        .library(name: "TreeSitterYamlscript", targets: ["TreeSitterYamlscript"]),
    ],
    dependencies: [
        .package(name: "SwiftTreeSitter", url: "https://github.com/tree-sitter/swift-tree-sitter", from: "0.9.0"),
    ],
    targets: [
        .target(
            name: "TreeSitterYamlscript",
            dependencies: [],
            path: ".",
            sources: sources,
            resources: [
                .copy("queries")
            ],
            publicHeadersPath: "bindings/swift",
            cSettings: [.headerSearchPath("src")]
        ),
        .testTarget(
            name: "TreeSitterYamlscriptTests",
            dependencies: [
                "SwiftTreeSitter",
                "TreeSitterYamlscript",
            ],
            path: "bindings/swift/TreeSitterYamlscriptTests"
        )
    ],
    cLanguageStandard: .c11
)
