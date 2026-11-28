// The external scanner handles the YAML layer of YAMLScript:
//
// - Indentation. Like Python's grammar, it emits INDENT, DEDENT and NEWLINE
//   tokens. A line that is more indented than the current block, in a place
//   where no new block can start, continues the expression before it, as
//   YAML's multi-line plain scalars do.
// - Mapping keys. YAML decides that a line is a mapping entry when it holds a
//   ": " outside quotes and brackets. At the start of each entry the scanner
//   reads ahead to the end of the line and emits a zero-width KEY_START when
//   it finds one, so the parser knows to read a key.
// - The ":" and "::" that end a key, the ":" of `x:f` chains, the "- " of
//   sequence items, and "|" and ">" block scalars.

#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum TokenType {
  NEWLINE,
  INDENT,
  DEDENT,
  KEY_START,
  COMPACT_START,
  COLON,
  DOUBLE_COLON,
  CHAIN_COLON,
  SEQ_DASH,
  BLOCK_SCALAR,
  SPLAT_STAR,
  ERROR_SENTINEL,
};

#define MAX_DEPTH 100

typedef struct {
  uint8_t depth;
  uint16_t indents[MAX_DEPTH];
  // A sequence written at the same indentation as its parent key, as in
  // "key:\n- a\n- b", ends at the first line at that indentation that is
  // not a "- " item.
  uint8_t same_indent_sequence[MAX_DEPTH];
  // After a DEDENT the scanner is at the start of a line, and may still owe
  // more DEDENTs or a NEWLINE for that line.
  bool after_dedent;
} Scanner;

typedef enum {
  LINE_OTHER,
  LINE_KEY,
  LINE_DASH,
  LINE_COLON,
  LINE_DOUBLE_COLON,
} LineKind;

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static inline bool is_space(int32_t c) { return c == ' ' || c == '\t'; }

static inline bool at_line_end(TSLexer *lexer) {
  return lexer->eof(lexer) || lexer->lookahead == '\n' || lexer->lookahead == '\r';
}

static inline bool at_blank(TSLexer *lexer) {
  return is_space(lexer->lookahead) || at_line_end(lexer);
}

static inline bool is_identifier_start(int32_t c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static void push(Scanner *scanner, uint16_t indent, bool same_indent_sequence) {
  if (scanner->depth < MAX_DEPTH) {
    scanner->indents[scanner->depth] = indent;
    scanner->same_indent_sequence[scanner->depth] = same_indent_sequence;
    scanner->depth++;
  }
}

static uint16_t current_indent(Scanner *scanner) { return scanner->indents[scanner->depth - 1]; }

// Reads from the start of an entry to the end of the line. The caller has
// already marked the token end at the start, so a LINE_KEY result gives a
// zero-width token there.
static LineKind scan_line(TSLexer *lexer) {
  int32_t prev = 0;
  int32_t first = lexer->lookahead;

  if (first == '-' || first == '?' || first == ':') {
    advance(lexer);
    if (at_blank(lexer)) {
      if (first == '-') {
        lexer->mark_end(lexer);
        return LINE_DASH;
      }
      if (first == ':') {
        lexer->mark_end(lexer);
        return LINE_COLON;
      }
      return LINE_OTHER;
    }
    if (first == ':' && lexer->lookahead == ':') {
      advance(lexer);
      if (at_blank(lexer)) {
        lexer->mark_end(lexer);
        return LINE_DOUBLE_COLON;
      }
    }
    prev = first;
  }

  int depth = 0;
  for (;;) {
    if (at_line_end(lexer)) return LINE_OTHER;
    int32_t c = lexer->lookahead;

    if (c == '#' && (prev == 0 || is_space(prev))) return LINE_OTHER;

    // A quote inside a plain scalar, as in `don't: 2`, is an ordinary
    // character.
    bool quote_can_start = prev == 0 || is_space(prev) || prev == '(' || prev == '[' ||
                           prev == '{' || prev == '-' || prev == '+';

    if (c == '"' && quote_can_start) {
      advance(lexer);
      while (lexer->lookahead != '"') {
        if (at_line_end(lexer)) return LINE_OTHER;
        if (lexer->lookahead == '\\') {
          advance(lexer);
          if (at_line_end(lexer)) return LINE_OTHER;
        }
        advance(lexer);
      }
      advance(lexer);
      prev = '"';
      continue;
    }

    if (c == '\'' && quote_can_start) {
      advance(lexer);
      for (;;) {
        if (at_line_end(lexer)) return LINE_OTHER;
        if (lexer->lookahead == '\'') {
          advance(lexer);
          if (lexer->lookahead == '\'') {
            advance(lexer);
            continue;
          }
          break;
        }
        advance(lexer);
      }
      prev = '\'';
      continue;
    }

    if (c == '\\') {
      advance(lexer);
      // A character literal such as \\( or \\: hides the character after it.
      if (lexer->lookahead == '\\') {
        advance(lexer);
        if (!at_line_end(lexer)) advance(lexer);
      }
      prev = 'x';
      continue;
    }

    if (c == '/' && (prev == 0 || is_space(prev) || prev == '(' || prev == '[' || prev == '{')) {
      advance(lexer);
      if (at_blank(lexer)) {
        prev = '/';
        continue;
      }
      // A regex literal.
      while (lexer->lookahead != '/') {
        if (at_line_end(lexer)) return LINE_OTHER;
        if (lexer->lookahead == '\\') advance(lexer);
        if (at_line_end(lexer)) return LINE_OTHER;
        advance(lexer);
      }
      advance(lexer);
      prev = '/';
      continue;
    }

    if (c == '(' || c == '[' || c == '{') depth++;
    if ((c == ')' || c == ']' || c == '}') && depth > 0) depth--;

    if (c == ':' && depth == 0) {
      advance(lexer);
      if (at_blank(lexer)) return LINE_KEY;
      prev = ':';
      continue;
    }

    advance(lexer);
    prev = c;
  }
}

static bool scan_block_scalar(Scanner *scanner, TSLexer *lexer) {
  advance(lexer);
  while (lexer->lookahead == '-' || lexer->lookahead == '+' ||
         (lexer->lookahead >= '0' && lexer->lookahead <= '9')) {
    advance(lexer);
  }
  if (!at_blank(lexer)) return false;
  while (!at_line_end(lexer)) advance(lexer);
  lexer->mark_end(lexer);

  uint16_t parent = current_indent(scanner);
  while (!lexer->eof(lexer)) {
    if (lexer->lookahead == '\r') advance(lexer);
    if (lexer->lookahead == '\n') advance(lexer);
    uint16_t column = 0;
    while (lexer->lookahead == ' ') {
      advance(lexer);
      column++;
    }
    if (at_line_end(lexer)) continue;
    if (column <= parent) break;
    while (!at_line_end(lexer)) advance(lexer);
    lexer->mark_end(lexer);
  }
  lexer->result_symbol = BLOCK_SCALAR;
  return true;
}

static bool scan_indent(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols,
                        uint16_t indent) {
  lexer->mark_end(lexer);
  bool dash_line = false;
  if (lexer->lookahead == '-') {
    advance(lexer);
    dash_line = at_blank(lexer);
  }

  uint16_t top = current_indent(scanner);
  bool top_is_sequence = scanner->same_indent_sequence[scanner->depth - 1];

  if (indent > top) {
    if (valid_symbols[INDENT]) {
      push(scanner, indent, false);
      lexer->result_symbol = INDENT;
      return true;
    }
    return false;
  }

  if (indent == top) {
    if (top_is_sequence && !dash_line && valid_symbols[DEDENT]) {
      scanner->depth--;
      scanner->after_dedent = true;
      lexer->result_symbol = DEDENT;
      return true;
    }
    if (dash_line && !top_is_sequence && valid_symbols[INDENT]) {
      push(scanner, indent, true);
      lexer->result_symbol = INDENT;
      return true;
    }
    if (valid_symbols[NEWLINE]) {
      lexer->result_symbol = NEWLINE;
      return true;
    }
    return false;
  }

  if (valid_symbols[DEDENT] && scanner->depth > 1) {
    scanner->depth--;
    scanner->after_dedent = true;
    lexer->result_symbol = DEDENT;
    return true;
  }
  return false;
}

static bool scan_line_break(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
  uint16_t indent = 0;
  for (;;) {
    if (lexer->eof(lexer)) {
      if (valid_symbols[DEDENT] && scanner->depth > 1) {
        scanner->depth--;
        lexer->result_symbol = DEDENT;
        return true;
      }
      return false;
    }
    if (lexer->lookahead == '\n') {
      skip(lexer);
      indent = 0;
    } else if (lexer->lookahead == '\r') {
      skip(lexer);
    } else if (lexer->lookahead == ' ') {
      skip(lexer);
      indent++;
    } else if (lexer->lookahead == '\t') {
      skip(lexer);
      indent += 8 - (indent % 8);
    } else if (lexer->lookahead == '#') {
      // A comment line doesn't count for indentation. The internal lexer
      // reads it, and the scanner looks again at the line break after it.
      return false;
    } else {
      break;
    }
  }
  return scan_indent(scanner, lexer, valid_symbols, indent);
}
bool tree_sitter_yamlscript_external_scanner_scan(void *payload, TSLexer *lexer,
                                                   const bool *valid_symbols) {
  Scanner *scanner = (Scanner *)payload;

  if (valid_symbols[ERROR_SENTINEL]) return false;

  if (scanner->after_dedent) {
    scanner->after_dedent = false;
    if (!at_line_end(lexer) &&
        (valid_symbols[NEWLINE] || valid_symbols[INDENT] || valid_symbols[DEDENT])) {
      return scan_indent(scanner, lexer, valid_symbols, (uint16_t)lexer->get_column(lexer));
    }
  }

  bool had_space = false;
  while (is_space(lexer->lookahead)) {
    skip(lexer);
    had_space = true;
  }

  if (at_line_end(lexer)) {
    if (valid_symbols[NEWLINE] || valid_symbols[INDENT] || valid_symbols[DEDENT]) {
      return scan_line_break(scanner, lexer, valid_symbols);
    }
    if (!valid_symbols[KEY_START] && !valid_symbols[COMPACT_START] && !valid_symbols[SEQ_DASH]) {
      return false;
    }
    // Blank lines before the first entry, as after a comment at the top of
    // the file.
    while (is_space(lexer->lookahead) || lexer->lookahead == '\n' || lexer->lookahead == '\r') {
      skip(lexer);
    }
    if (lexer->eof(lexer) || lexer->lookahead == '#') return false;
    had_space = true;
  }

  if (valid_symbols[BLOCK_SCALAR] && (lexer->lookahead == '|' || lexer->lookahead == '>')) {
    return scan_block_scalar(scanner, lexer);
  }

  if (valid_symbols[KEY_START] || valid_symbols[COMPACT_START]) {
    uint16_t column = (uint16_t)lexer->get_column(lexer);
    lexer->mark_end(lexer);
    if (valid_symbols[COMPACT_START] && lexer->lookahead == '-') {
      // A sequence that starts on the same line, as in "- - 1".
      advance(lexer);
      if (at_blank(lexer)) {
        push(scanner, column, false);
        lexer->result_symbol = COMPACT_START;
        return true;
      }
      return false;
    }
    switch (scan_line(lexer)) {
      case LINE_KEY:
        if (valid_symbols[COMPACT_START]) {
          push(scanner, column, false);
          lexer->result_symbol = COMPACT_START;
          return true;
        }
        lexer->result_symbol = KEY_START;
        return true;
      case LINE_DASH:
        if (valid_symbols[SEQ_DASH]) {
          lexer->result_symbol = SEQ_DASH;
          return true;
        }
        return false;
      case LINE_COLON:
        if (valid_symbols[COLON]) {
          lexer->result_symbol = COLON;
          return true;
        }
        return false;
      case LINE_DOUBLE_COLON:
        if (valid_symbols[DOUBLE_COLON]) {
          lexer->result_symbol = DOUBLE_COLON;
          return true;
        }
        return false;
      default:
        return false;
    }
  }

  if (lexer->lookahead == ':' &&
      (valid_symbols[COLON] || valid_symbols[DOUBLE_COLON] || valid_symbols[CHAIN_COLON])) {
    advance(lexer);
    lexer->mark_end(lexer);
    if (at_blank(lexer)) {
      if (valid_symbols[COLON]) {
        lexer->result_symbol = COLON;
        return true;
      }
      return false;
    }
    if (lexer->lookahead == ':') {
      advance(lexer);
      if (at_blank(lexer) && valid_symbols[DOUBLE_COLON]) {
        lexer->mark_end(lexer);
        lexer->result_symbol = DOUBLE_COLON;
        return true;
      }
      return false;
    }
    if (!had_space && valid_symbols[CHAIN_COLON] && is_identifier_start(lexer->lookahead)) {
      lexer->result_symbol = CHAIN_COLON;
      return true;
    }
    return false;
  }

  // `*rest` gathers the remaining values. `a * b` multiplies.
  if (lexer->lookahead == '*' && valid_symbols[SPLAT_STAR]) {
    advance(lexer);
    if (is_identifier_start(lexer->lookahead)) {
      lexer->mark_end(lexer);
      lexer->result_symbol = SPLAT_STAR;
      return true;
    }
    return false;
  }

  if (lexer->lookahead == '-' && valid_symbols[SEQ_DASH]) {
    advance(lexer);
    if (at_blank(lexer)) {
      lexer->mark_end(lexer);
      lexer->result_symbol = SEQ_DASH;
      return true;
    }
    return false;
  }

  return false;
}

void *tree_sitter_yamlscript_external_scanner_create(void) {
  Scanner *scanner = (Scanner *)calloc(1, sizeof(Scanner));
  scanner->depth = 1;
  scanner->indents[0] = 0;
  return scanner;
}

void tree_sitter_yamlscript_external_scanner_destroy(void *payload) { free(payload); }

unsigned tree_sitter_yamlscript_external_scanner_serialize(void *payload, char *buffer) {
  Scanner *scanner = (Scanner *)payload;
  unsigned size = 0;
  buffer[size++] = (char)scanner->after_dedent;
  buffer[size++] = (char)scanner->depth;
  for (uint8_t i = 0; i < scanner->depth; i++) {
    buffer[size++] = (char)(scanner->indents[i] & 0xff);
    buffer[size++] = (char)(scanner->indents[i] >> 8);
    buffer[size++] = (char)scanner->same_indent_sequence[i];
  }
  return size;
}

void tree_sitter_yamlscript_external_scanner_deserialize(void *payload, const char *buffer,
                                                         unsigned length) {
  Scanner *scanner = (Scanner *)payload;
  scanner->depth = 1;
  scanner->indents[0] = 0;
  scanner->same_indent_sequence[0] = 0;
  scanner->after_dedent = false;
  if (length < 2) return;
  unsigned size = 0;
  scanner->after_dedent = buffer[size++];
  uint8_t depth = (uint8_t)buffer[size++];
  if (depth == 0 || depth > MAX_DEPTH) return;
  for (uint8_t i = 0; i < depth && size + 3 <= length; i++) {
    scanner->indents[i] = (uint16_t)((uint8_t)buffer[size] | ((uint8_t)buffer[size + 1] << 8));
    scanner->same_indent_sequence[i] = (uint8_t)buffer[size + 2];
    size += 3;
  }
  scanner->depth = depth;
}
