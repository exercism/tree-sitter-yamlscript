package tree_sitter_yamlscript_test

import (
	"testing"

	tree_sitter "github.com/tree-sitter/go-tree-sitter"
	tree_sitter_yamlscript "github.com/exercism/tree-sitter-yamlscript/bindings/go"
)

func TestCanLoadGrammar(t *testing.T) {
	language := tree_sitter.NewLanguage(tree_sitter_yamlscript.Language())
	if language == nil {
		t.Errorf("Error loading YAMLScript grammar")
	}
}
