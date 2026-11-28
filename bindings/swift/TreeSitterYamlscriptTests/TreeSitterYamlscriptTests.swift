import XCTest
import SwiftTreeSitter
import TreeSitterYamlscript

final class TreeSitterYamlscriptTests: XCTestCase {
    func testCanLoadGrammar() throws {
        let parser = Parser()
        let language = Language(language: tree_sitter_yamlscript())
        XCTAssertNoThrow(try parser.setLanguage(language),
                         "Error loading YAMLScript grammar")
    }
}
