== std-json.byn
notEmitted boundary 0
notEmitted relational 0
notEmitted logical 3
notEmitted condition 18
notEmitted bool 3
notEmitted arithmetic 0
notEmitted literal 3
notEmitted negation 0
notEmitted statement 0
notEmitted emptyReturn 18
notEmitted variant 69
switches 340
{
  "version": 1,
  "sites": [
    {
      "id": 1,
      "file": "<std>/json/reader.byn",
      "line": 381,
      "column": 23,
      "operator": "logical",
      "original": "b >= '0' && b <= '9'",
      "mutated": "b >= '0' || b <= '9'"
    },
    {
      "id": 2,
      "file": "<std>/json/reader.byn",
      "line": 381,
      "column": 23,
      "operator": "boundary",
      "original": "b >= '0'",
      "mutated": "b > '0'"
    },
    {
      "id": 3,
      "file": "<std>/json/reader.byn",
      "line": 381,
      "column": 23,
      "operator": "relational",
      "original": "b >= '0'",
      "mutated": "b < '0'"
    },
    {
      "id": 4,
      "file": "<std>/json/reader.byn",
      "line": 381,
      "column": 35,
      "operator": "boundary",
      "original": "b <= '9'",
      "mutated": "b < '9'"
    },
    {
      "id": 5,
      "file": "<std>/json/reader.byn",
      "line": 381,
      "column": 35,
      "operator": "relational",
      "original": "b <= '9'",
      "mutated": "b > '9'"
    },
    {
      "id": 6,
      "file": "<std>/json/value.byn",
      "line": 51,
      "column": 17,
      "operator": "statement",
      "original": "items.append(try treeOf(ref reader, from: token))",
      "mutated": ""
    },
    {
      "id": 7,
      "file": "<std>/json/value.byn",
      "line": 61,
      "column": 25,
      "operator": "statement",
      "original": "members.append(JsonMember { key: name, value: try treeOf(ref reader, from: next) })",
      "mutated": ""
    },
    {
      "id": 8,
      "file": "<std>/json/value.byn",
      "line": 76,
      "column": 24,
      "operator": "statement",
      "original": "sb.append(\"null\")",
      "mutated": ""
    },
    {
      "id": 9,
      "file": "<std>/json/value.byn",
      "line": 77,
      "column": 32,
      "operator": "statement",
      "original": "sb.append(value ? \"true\" : \"false\")",
      "mutated": ""
    },
    {
      "id": 10,
      "file": "<std>/json/value.byn",
      "line": 79,
      "column": 32,
      "operator": "statement",
      "original": "quoteInto(ref sb, from: value)",
      "mutated": ""
    },
    {
      "id": 11,
      "file": "<std>/json/value.byn",
      "line": 81,
      "column": 36,
      "operator": "condition",
      "original": "level >= maxDepth",
      "mutated": "!(level >= maxDepth)"
    },
    {
      "id": 12,
      "file": "<std>/json/value.byn",
      "line": 81,
      "column": 36,
      "operator": "boundary",
      "original": "level >= maxDepth",
      "mutated": "level > maxDepth"
    },
    {
      "id": 13,
      "file": "<std>/json/value.byn",
      "line": 81,
      "column": 36,
      "operator": "relational",
      "original": "level >= maxDepth",
      "mutated": "level < maxDepth"
    },
    {
      "id": 14,
      "file": "<std>/json/value.byn",
      "line": 81,
      "column": 18,
      "operator": "variant",
      "original": ".nestedTooDeep",
      "mutated": ".nonFinite"
    },
    {
      "id": 15,
      "file": "<std>/json/value.byn",
      "line": 82,
      "column": 16,
      "operator": "condition",
      "original": "items.length == 0",
      "mutated": "!(items.length == 0)"
    },
    {
      "id": 16,
      "file": "<std>/json/value.byn",
      "line": 82,
      "column": 16,
      "operator": "relational",
      "original": "items.length == 0",
      "mutated": "items.length != 0"
    },
    {
      "id": 17,
      "file": "<std>/json/value.byn",
      "line": 82,
      "column": 32,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 18,
      "file": "<std>/json/value.byn",
      "line": 82,
      "column": 32,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 19,
      "file": "<std>/json/value.byn",
      "line": 83,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"[]\")",
      "mutated": ""
    },
    {
      "id": 20,
      "file": "<std>/json/value.byn",
      "line": 86,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"[\")",
      "mutated": ""
    },
    {
      "id": 21,
      "file": "<std>/json/value.byn",
      "line": 87,
      "column": 22,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 22,
      "file": "<std>/json/value.byn",
      "line": 87,
      "column": 22,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 23,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 17,
      "operator": "statement",
      "original": "separate(ref sb, by: indent, at: level + 1, first: i == 0)",
      "mutated": ""
    },
    {
      "id": 24,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 50,
      "operator": "arithmetic",
      "original": "level + 1",
      "mutated": "level - 1"
    },
    {
      "id": 25,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 58,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 26,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 58,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 27,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 68,
      "operator": "relational",
      "original": "i == 0",
      "mutated": "i != 0"
    },
    {
      "id": 28,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 73,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 29,
      "file": "<std>/json/value.byn",
      "line": 88,
      "column": 73,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 30,
      "file": "<std>/json/value.byn",
      "line": 89,
      "column": 72,
      "operator": "arithmetic",
      "original": "level + 1",
      "mutated": "level - 1"
    },
    {
      "id": 31,
      "file": "<std>/json/value.byn",
      "line": 89,
      "column": 80,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 32,
      "file": "<std>/json/value.byn",
      "line": 89,
      "column": 80,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 33,
      "file": "<std>/json/value.byn",
      "line": 91,
      "column": 13,
      "operator": "statement",
      "original": "newline(ref sb, by: indent, at: level)",
      "mutated": ""
    },
    {
      "id": 34,
      "file": "<std>/json/value.byn",
      "line": 92,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"]\")",
      "mutated": ""
    },
    {
      "id": 35,
      "file": "<std>/json/value.byn",
      "line": 94,
      "column": 36,
      "operator": "condition",
      "original": "level >= maxDepth",
      "mutated": "!(level >= maxDepth)"
    },
    {
      "id": 36,
      "file": "<std>/json/value.byn",
      "line": 94,
      "column": 36,
      "operator": "boundary",
      "original": "level >= maxDepth",
      "mutated": "level > maxDepth"
    },
    {
      "id": 37,
      "file": "<std>/json/value.byn",
      "line": 94,
      "column": 36,
      "operator": "relational",
      "original": "level >= maxDepth",
      "mutated": "level < maxDepth"
    },
    {
      "id": 38,
      "file": "<std>/json/value.byn",
      "line": 94,
      "column": 18,
      "operator": "variant",
      "original": ".nestedTooDeep",
      "mutated": ".nonFinite"
    },
    {
      "id": 39,
      "file": "<std>/json/value.byn",
      "line": 95,
      "column": 16,
      "operator": "condition",
      "original": "members.length == 0",
      "mutated": "!(members.length == 0)"
    },
    {
      "id": 40,
      "file": "<std>/json/value.byn",
      "line": 95,
      "column": 16,
      "operator": "relational",
      "original": "members.length == 0",
      "mutated": "members.length != 0"
    },
    {
      "id": 41,
      "file": "<std>/json/value.byn",
      "line": 95,
      "column": 34,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 42,
      "file": "<std>/json/value.byn",
      "line": 95,
      "column": 34,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 43,
      "file": "<std>/json/value.byn",
      "line": 96,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"{}\")",
      "mutated": ""
    },
    {
      "id": 44,
      "file": "<std>/json/value.byn",
      "line": 99,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"{\")",
      "mutated": ""
    },
    {
      "id": 45,
      "file": "<std>/json/value.byn",
      "line": 100,
      "column": 22,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 46,
      "file": "<std>/json/value.byn",
      "line": 100,
      "column": 22,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 47,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 17,
      "operator": "statement",
      "original": "separate(ref sb, by: indent, at: level + 1, first: i == 0)",
      "mutated": ""
    },
    {
      "id": 48,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 50,
      "operator": "arithmetic",
      "original": "level + 1",
      "mutated": "level - 1"
    },
    {
      "id": 49,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 58,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 50,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 58,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 51,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 68,
      "operator": "relational",
      "original": "i == 0",
      "mutated": "i != 0"
    },
    {
      "id": 52,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 73,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 53,
      "file": "<std>/json/value.byn",
      "line": 101,
      "column": 73,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 54,
      "file": "<std>/json/value.byn",
      "line": 102,
      "column": 17,
      "operator": "statement",
      "original": "quoteInto(ref sb, from: members[i].key)",
      "mutated": ""
    },
    {
      "id": 55,
      "file": "<std>/json/value.byn",
      "line": 103,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\": \")",
      "mutated": ""
    },
    {
      "id": 56,
      "file": "<std>/json/value.byn",
      "line": 104,
      "column": 80,
      "operator": "arithmetic",
      "original": "level + 1",
      "mutated": "level - 1"
    },
    {
      "id": 57,
      "file": "<std>/json/value.byn",
      "line": 104,
      "column": 88,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 58,
      "file": "<std>/json/value.byn",
      "line": 104,
      "column": 88,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 59,
      "file": "<std>/json/value.byn",
      "line": 106,
      "column": 13,
      "operator": "statement",
      "original": "newline(ref sb, by: indent, at: level)",
      "mutated": ""
    },
    {
      "id": 60,
      "file": "<std>/json/value.byn",
      "line": 107,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"}\")",
      "mutated": ""
    },
    {
      "id": 61,
      "file": "<std>/json/value.byn",
      "line": 114,
      "column": 8,
      "operator": "condition",
      "original": "isNumberText(text)",
      "mutated": "!(isNumberText(text))"
    },
    {
      "id": 62,
      "file": "<std>/json/value.byn",
      "line": 115,
      "column": 9,
      "operator": "statement",
      "original": "sb.append(text)",
      "mutated": ""
    },
    {
      "id": 63,
      "file": "<std>/json/value.byn",
      "line": 118,
      "column": 24,
      "operator": "condition",
      "original": "value - value != 0.0",
      "mutated": "!(value - value != 0.0)"
    },
    {
      "id": 64,
      "file": "<std>/json/value.byn",
      "line": 118,
      "column": 24,
      "operator": "relational",
      "original": "value - value != 0.0",
      "mutated": "value - value == 0.0"
    },
    {
      "id": 65,
      "file": "<std>/json/value.byn",
      "line": 118,
      "column": 24,
      "operator": "arithmetic",
      "original": "value - value",
      "mutated": "value + value"
    },
    {
      "id": 66,
      "file": "<std>/json/value.byn",
      "line": 118,
      "column": 10,
      "operator": "variant",
      "original": ".nonFinite",
      "mutated": ".nestedTooDeep"
    },
    {
      "id": 67,
      "file": "<std>/json/value.byn",
      "line": 119,
      "column": 5,
      "operator": "statement",
      "original": "sb.append($\"{value}\")",
      "mutated": ""
    },
    {
      "id": 68,
      "file": "<std>/json/value.byn",
      "line": 125,
      "column": 46,
      "operator": "bool",
      "original": "false",
      "mutated": "true"
    },
    {
      "id": 69,
      "file": "<std>/json/value.byn",
      "line": 126,
      "column": 12,
      "operator": "emptyReturn",
      "original": "token is .number(_, let digits) && digits.length == text.length",
      "mutated": "false"
    },
    {
      "id": 70,
      "file": "<std>/json/value.byn",
      "line": 126,
      "column": 47,
      "operator": "relational",
      "original": "digits.length == text.length",
      "mutated": "digits.length != text.length"
    },
    {
      "id": 71,
      "file": "<std>/json/value.byn",
      "line": 131,
      "column": 8,
      "operator": "condition",
      "original": "!first",
      "mutated": "!(!first)"
    },
    {
      "id": 72,
      "file": "<std>/json/value.byn",
      "line": 132,
      "column": 9,
      "operator": "statement",
      "original": "sb.append(indent > 0 ? \",\" : \", \")",
      "mutated": ""
    },
    {
      "id": 73,
      "file": "<std>/json/value.byn",
      "line": 132,
      "column": 19,
      "operator": "boundary",
      "original": "indent > 0",
      "mutated": "indent >= 0"
    },
    {
      "id": 74,
      "file": "<std>/json/value.byn",
      "line": 132,
      "column": 19,
      "operator": "relational",
      "original": "indent > 0",
      "mutated": "indent <= 0"
    },
    {
      "id": 75,
      "file": "<std>/json/value.byn",
      "line": 132,
      "column": 28,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 76,
      "file": "<std>/json/value.byn",
      "line": 132,
      "column": 28,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 77,
      "file": "<std>/json/value.byn",
      "line": 134,
      "column": 5,
      "operator": "statement",
      "original": "newline(ref sb, by: indent, at: level)",
      "mutated": ""
    },
    {
      "id": 78,
      "file": "<std>/json/value.byn",
      "line": 138,
      "column": 15,
      "operator": "condition",
      "original": "indent <= 0",
      "mutated": "!(indent <= 0)"
    },
    {
      "id": 79,
      "file": "<std>/json/value.byn",
      "line": 138,
      "column": 15,
      "operator": "boundary",
      "original": "indent <= 0",
      "mutated": "indent < 0"
    },
    {
      "id": 80,
      "file": "<std>/json/value.byn",
      "line": 138,
      "column": 15,
      "operator": "relational",
      "original": "indent <= 0",
      "mutated": "indent > 0"
    },
    {
      "id": 81,
      "file": "<std>/json/value.byn",
      "line": 138,
      "column": 25,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 82,
      "file": "<std>/json/value.byn",
      "line": 138,
      "column": 25,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 83,
      "file": "<std>/json/value.byn",
      "line": 139,
      "column": 5,
      "operator": "statement",
      "original": "sb.append(\"\\n\")",
      "mutated": ""
    },
    {
      "id": 84,
      "file": "<std>/json/value.byn",
      "line": 140,
      "column": 5,
      "operator": "statement",
      "original": "sb.appendRepeated(' ', by: indent * level)",
      "mutated": ""
    },
    {
      "id": 85,
      "file": "<std>/json/value.byn",
      "line": 140,
      "column": 32,
      "operator": "arithmetic",
      "original": "indent * level",
      "mutated": "indent / level"
    },
    {
      "id": 86,
      "file": "<std>/json/value.byn",
      "line": 146,
      "column": 5,
      "operator": "statement",
      "original": "sb.append(\"\\\"\")",
      "mutated": ""
    },
    {
      "id": 87,
      "file": "<std>/json/value.byn",
      "line": 149,
      "column": 12,
      "operator": "condition",
      "original": "r == '\"'",
      "mutated": "!(r == '\"')"
    },
    {
      "id": 88,
      "file": "<std>/json/value.byn",
      "line": 149,
      "column": 12,
      "operator": "relational",
      "original": "r == '\"'",
      "mutated": "r != '\"'"
    },
    {
      "id": 89,
      "file": "<std>/json/value.byn",
      "line": 150,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\\\\"\")",
      "mutated": ""
    },
    {
      "id": 90,
      "file": "<std>/json/value.byn",
      "line": 151,
      "column": 19,
      "operator": "condition",
      "original": "r == '\\\\'",
      "mutated": "!(r == '\\\\')"
    },
    {
      "id": 91,
      "file": "<std>/json/value.byn",
      "line": 151,
      "column": 19,
      "operator": "relational",
      "original": "r == '\\\\'",
      "mutated": "r != '\\\\'"
    },
    {
      "id": 92,
      "file": "<std>/json/value.byn",
      "line": 152,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\\\\\\")",
      "mutated": ""
    },
    {
      "id": 93,
      "file": "<std>/json/value.byn",
      "line": 153,
      "column": 19,
      "operator": "condition",
      "original": "r == '\\n'",
      "mutated": "!(r == '\\n')"
    },
    {
      "id": 94,
      "file": "<std>/json/value.byn",
      "line": 153,
      "column": 19,
      "operator": "relational",
      "original": "r == '\\n'",
      "mutated": "r != '\\n'"
    },
    {
      "id": 95,
      "file": "<std>/json/value.byn",
      "line": 154,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\n\")",
      "mutated": ""
    },
    {
      "id": 96,
      "file": "<std>/json/value.byn",
      "line": 155,
      "column": 19,
      "operator": "condition",
      "original": "r == '\\r'",
      "mutated": "!(r == '\\r')"
    },
    {
      "id": 97,
      "file": "<std>/json/value.byn",
      "line": 155,
      "column": 19,
      "operator": "relational",
      "original": "r == '\\r'",
      "mutated": "r != '\\r'"
    },
    {
      "id": 98,
      "file": "<std>/json/value.byn",
      "line": 156,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\r\")",
      "mutated": ""
    },
    {
      "id": 99,
      "file": "<std>/json/value.byn",
      "line": 157,
      "column": 19,
      "operator": "condition",
      "original": "r == '\\t'",
      "mutated": "!(r == '\\t')"
    },
    {
      "id": 100,
      "file": "<std>/json/value.byn",
      "line": 157,
      "column": 19,
      "operator": "relational",
      "original": "r == '\\t'",
      "mutated": "r != '\\t'"
    },
    {
      "id": 101,
      "file": "<std>/json/value.byn",
      "line": 158,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\t\")",
      "mutated": ""
    },
    {
      "id": 102,
      "file": "<std>/json/value.byn",
      "line": 159,
      "column": 19,
      "operator": "condition",
      "original": "cp == 0x8",
      "mutated": "!(cp == 0x8)"
    },
    {
      "id": 103,
      "file": "<std>/json/value.byn",
      "line": 159,
      "column": 19,
      "operator": "relational",
      "original": "cp == 0x8",
      "mutated": "cp != 0x8"
    },
    {
      "id": 104,
      "file": "<std>/json/value.byn",
      "line": 159,
      "column": 25,
      "operator": "literal",
      "original": "0x8",
      "mutated": "9"
    },
    {
      "id": 105,
      "file": "<std>/json/value.byn",
      "line": 159,
      "column": 25,
      "operator": "literal",
      "original": "0x8",
      "mutated": "7"
    },
    {
      "id": 106,
      "file": "<std>/json/value.byn",
      "line": 160,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\b\")",
      "mutated": ""
    },
    {
      "id": 107,
      "file": "<std>/json/value.byn",
      "line": 161,
      "column": 19,
      "operator": "condition",
      "original": "cp == 0xC",
      "mutated": "!(cp == 0xC)"
    },
    {
      "id": 108,
      "file": "<std>/json/value.byn",
      "line": 161,
      "column": 19,
      "operator": "relational",
      "original": "cp == 0xC",
      "mutated": "cp != 0xC"
    },
    {
      "id": 109,
      "file": "<std>/json/value.byn",
      "line": 161,
      "column": 25,
      "operator": "literal",
      "original": "0xC",
      "mutated": "13"
    },
    {
      "id": 110,
      "file": "<std>/json/value.byn",
      "line": 161,
      "column": 25,
      "operator": "literal",
      "original": "0xC",
      "mutated": "11"
    },
    {
      "id": 111,
      "file": "<std>/json/value.byn",
      "line": 162,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(\"\\\\f\")",
      "mutated": ""
    },
    {
      "id": 112,
      "file": "<std>/json/value.byn",
      "line": 164,
      "column": 13,
      "operator": "statement",
      "original": "sb.append($\"{r}\")",
      "mutated": ""
    },
    {
      "id": 113,
      "file": "<std>/json/value.byn",
      "line": 165,
      "column": 19,
      "operator": "condition",
      "original": "cp > 0xFFFF",
      "mutated": "!(cp > 0xFFFF)"
    },
    {
      "id": 114,
      "file": "<std>/json/value.byn",
      "line": 165,
      "column": 19,
      "operator": "boundary",
      "original": "cp > 0xFFFF",
      "mutated": "cp >= 0xFFFF"
    },
    {
      "id": 115,
      "file": "<std>/json/value.byn",
      "line": 165,
      "column": 19,
      "operator": "relational",
      "original": "cp > 0xFFFF",
      "mutated": "cp <= 0xFFFF"
    },
    {
      "id": 116,
      "file": "<std>/json/value.byn",
      "line": 165,
      "column": 24,
      "operator": "literal",
      "original": "0xFFFF",
      "mutated": "65536"
    },
    {
      "id": 117,
      "file": "<std>/json/value.byn",
      "line": 165,
      "column": 24,
      "operator": "literal",
      "original": "0xFFFF",
      "mutated": "65534"
    },
    {
      "id": 118,
      "file": "<std>/json/value.byn",
      "line": 166,
      "column": 21,
      "operator": "arithmetic",
      "original": "cp - 0x10000",
      "mutated": "cp + 0x10000"
    },
    {
      "id": 119,
      "file": "<std>/json/value.byn",
      "line": 166,
      "column": 26,
      "operator": "literal",
      "original": "0x10000",
      "mutated": "65537"
    },
    {
      "id": 120,
      "file": "<std>/json/value.byn",
      "line": 166,
      "column": 26,
      "operator": "literal",
      "original": "0x10000",
      "mutated": "65535"
    },
    {
      "id": 121,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 13,
      "operator": "statement",
      "original": "unitInto(ref sb, from: 0xD800 + v / 0x400)",
      "mutated": ""
    },
    {
      "id": 122,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 36,
      "operator": "arithmetic",
      "original": "0xD800 + v / 0x400",
      "mutated": "0xD800 - v / 0x400"
    },
    {
      "id": 123,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 36,
      "operator": "literal",
      "original": "0xD800",
      "mutated": "55297"
    },
    {
      "id": 124,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 36,
      "operator": "literal",
      "original": "0xD800",
      "mutated": "55295"
    },
    {
      "id": 125,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 45,
      "operator": "arithmetic",
      "original": "v / 0x400",
      "mutated": "v * 0x400"
    },
    {
      "id": 126,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 49,
      "operator": "literal",
      "original": "0x400",
      "mutated": "1025"
    },
    {
      "id": 127,
      "file": "<std>/json/value.byn",
      "line": 167,
      "column": 49,
      "operator": "literal",
      "original": "0x400",
      "mutated": "1023"
    },
    {
      "id": 128,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 13,
      "operator": "statement",
      "original": "unitInto(ref sb, from: 0xDC00 + v % 0x400)",
      "mutated": ""
    },
    {
      "id": 129,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 36,
      "operator": "arithmetic",
      "original": "0xDC00 + v % 0x400",
      "mutated": "0xDC00 - v % 0x400"
    },
    {
      "id": 130,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 36,
      "operator": "literal",
      "original": "0xDC00",
      "mutated": "56321"
    },
    {
      "id": 131,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 36,
      "operator": "literal",
      "original": "0xDC00",
      "mutated": "56319"
    },
    {
      "id": 132,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 45,
      "operator": "arithmetic",
      "original": "v % 0x400",
      "mutated": "v * 0x400"
    },
    {
      "id": 133,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 49,
      "operator": "literal",
      "original": "0x400",
      "mutated": "1025"
    },
    {
      "id": 134,
      "file": "<std>/json/value.byn",
      "line": 168,
      "column": 49,
      "operator": "literal",
      "original": "0x400",
      "mutated": "1023"
    },
    {
      "id": 135,
      "file": "<std>/json/value.byn",
      "line": 170,
      "column": 13,
      "operator": "statement",
      "original": "unitInto(ref sb, from: cp)",
      "mutated": ""
    },
    {
      "id": 136,
      "file": "<std>/json/value.byn",
      "line": 173,
      "column": 5,
      "operator": "statement",
      "original": "sb.append(\"\\\"\")",
      "mutated": ""
    },
    {
      "id": 137,
      "file": "<std>/json/value.byn",
      "line": 177,
      "column": 5,
      "operator": "statement",
      "original": "sb.append(\"\\\\u\")",
      "mutated": ""
    },
    {
      "id": 138,
      "file": "<std>/json/value.byn",
      "line": 179,
      "column": 5,
      "operator": "statement",
      "original": "sb.appendRepeated('0', by: 4 - digits.length)",
      "mutated": ""
    },
    {
      "id": 139,
      "file": "<std>/json/value.byn",
      "line": 179,
      "column": 32,
      "operator": "arithmetic",
      "original": "4 - digits.length",
      "mutated": "4 + digits.length"
    },
    {
      "id": 140,
      "file": "<std>/json/value.byn",
      "line": 179,
      "column": 32,
      "operator": "literal",
      "original": "4",
      "mutated": "5"
    },
    {
      "id": 141,
      "file": "<std>/json/value.byn",
      "line": 179,
      "column": 32,
      "operator": "literal",
      "original": "4",
      "mutated": "3"
    },
    {
      "id": 142,
      "file": "<std>/json/value.byn",
      "line": 180,
      "column": 5,
      "operator": "statement",
      "original": "sb.append(digits)",
      "mutated": ""
    },
    {
      "id": 143,
      "file": "<std>/json/reader.byn",
      "line": 70,
      "column": 16,
      "operator": "emptyReturn",
      "original": "nextToken() catch switch {\n            JsonError e => {\n                state = .failed(error: e)\n                fail e\n            },\n        }",
      "mutated": "null"
    },
    {
      "id": 144,
      "file": "<std>/json/reader.byn",
      "line": 72,
      "column": 17,
      "operator": "statement",
      "original": "state = .failed(error: e)",
      "mutated": ""
    },
    {
      "id": 145,
      "file": "<std>/json/reader.byn",
      "line": 79,
      "column": 9,
      "operator": "statement",
      "original": "skipSpace()",
      "mutated": ""
    },
    {
      "id": 146,
      "file": "<std>/json/reader.byn",
      "line": 86,
      "column": 18,
      "operator": "condition",
      "original": "pos < text.length",
      "mutated": "!(pos < text.length)"
    },
    {
      "id": 147,
      "file": "<std>/json/reader.byn",
      "line": 86,
      "column": 18,
      "operator": "boundary",
      "original": "pos < text.length",
      "mutated": "pos <= text.length"
    },
    {
      "id": 148,
      "file": "<std>/json/reader.byn",
      "line": 86,
      "column": 18,
      "operator": "relational",
      "original": "pos < text.length",
      "mutated": "pos >= text.length"
    },
    {
      "id": 149,
      "file": "<std>/json/reader.byn",
      "line": 94,
      "column": 14,
      "operator": "condition",
      "original": "pos >= text.length",
      "mutated": "!(pos >= text.length)"
    },
    {
      "id": 150,
      "file": "<std>/json/reader.byn",
      "line": 94,
      "column": 14,
      "operator": "boundary",
      "original": "pos >= text.length",
      "mutated": "pos > text.length"
    },
    {
      "id": 151,
      "file": "<std>/json/reader.byn",
      "line": 94,
      "column": 14,
      "operator": "relational",
      "original": "pos >= text.length",
      "mutated": "pos < text.length"
    },
    {
      "id": 152,
      "file": "<std>/json/reader.byn",
      "line": 96,
      "column": 43,
      "operator": "condition",
      "original": "peek() == ']'",
      "mutated": "!(peek() == ']')"
    },
    {
      "id": 153,
      "file": "<std>/json/reader.byn",
      "line": 96,
      "column": 43,
      "operator": "relational",
      "original": "peek() == ']'",
      "mutated": "peek() != ']'"
    },
    {
      "id": 154,
      "file": "<std>/json/reader.byn",
      "line": 96,
      "column": 20,
      "operator": "emptyReturn",
      "original": "close(as: .endList)",
      "mutated": "null"
    },
    {
      "id": 155,
      "file": "<std>/json/reader.byn",
      "line": 102,
      "column": 18,
      "operator": "condition",
      "original": "peek() != ','",
      "mutated": "!(peek() != ',')"
    },
    {
      "id": 156,
      "file": "<std>/json/reader.byn",
      "line": 102,
      "column": 18,
      "operator": "relational",
      "original": "peek() != ','",
      "mutated": "peek() == ','"
    },
    {
      "id": 157,
      "file": "<std>/json/reader.byn",
      "line": 103,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 158,
      "file": "<std>/json/reader.byn",
      "line": 103,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 159,
      "file": "<std>/json/reader.byn",
      "line": 103,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 160,
      "file": "<std>/json/reader.byn",
      "line": 103,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 161,
      "file": "<std>/json/reader.byn",
      "line": 104,
      "column": 13,
      "operator": "statement",
      "original": "skipSpace()",
      "mutated": ""
    },
    {
      "id": 162,
      "file": "<std>/json/reader.byn",
      "line": 105,
      "column": 13,
      "operator": "statement",
      "original": "state = .listValue",
      "mutated": ""
    },
    {
      "id": 163,
      "file": "<std>/json/reader.byn",
      "line": 107,
      "column": 45,
      "operator": "condition",
      "original": "peek() == '}'",
      "mutated": "!(peek() == '}')"
    },
    {
      "id": 164,
      "file": "<std>/json/reader.byn",
      "line": 107,
      "column": 45,
      "operator": "relational",
      "original": "peek() == '}'",
      "mutated": "peek() != '}'"
    },
    {
      "id": 165,
      "file": "<std>/json/reader.byn",
      "line": 107,
      "column": 20,
      "operator": "emptyReturn",
      "original": "close(as: .endObject)",
      "mutated": "null"
    },
    {
      "id": 166,
      "file": "<std>/json/reader.byn",
      "line": 113,
      "column": 18,
      "operator": "condition",
      "original": "peek() != ','",
      "mutated": "!(peek() != ',')"
    },
    {
      "id": 167,
      "file": "<std>/json/reader.byn",
      "line": 113,
      "column": 18,
      "operator": "relational",
      "original": "peek() != ','",
      "mutated": "peek() == ','"
    },
    {
      "id": 168,
      "file": "<std>/json/reader.byn",
      "line": 114,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 169,
      "file": "<std>/json/reader.byn",
      "line": 114,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 170,
      "file": "<std>/json/reader.byn",
      "line": 114,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 171,
      "file": "<std>/json/reader.byn",
      "line": 114,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 172,
      "file": "<std>/json/reader.byn",
      "line": 115,
      "column": 13,
      "operator": "statement",
      "original": "skipSpace()",
      "mutated": ""
    },
    {
      "id": 173,
      "file": "<std>/json/reader.byn",
      "line": 116,
      "column": 13,
      "operator": "statement",
      "original": "state = .objectKey",
      "mutated": ""
    },
    {
      "id": 174,
      "file": "<std>/json/reader.byn",
      "line": 118,
      "column": 102,
      "operator": "condition",
      "original": "peek() != ':'",
      "mutated": "!(peek() != ':')"
    },
    {
      "id": 175,
      "file": "<std>/json/reader.byn",
      "line": 118,
      "column": 102,
      "operator": "relational",
      "original": "peek() != ':'",
      "mutated": "peek() == ':'"
    },
    {
      "id": 176,
      "file": "<std>/json/reader.byn",
      "line": 119,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 177,
      "file": "<std>/json/reader.byn",
      "line": 119,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 178,
      "file": "<std>/json/reader.byn",
      "line": 119,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 179,
      "file": "<std>/json/reader.byn",
      "line": 119,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 180,
      "file": "<std>/json/reader.byn",
      "line": 120,
      "column": 13,
      "operator": "statement",
      "original": "skipSpace()",
      "mutated": ""
    },
    {
      "id": 181,
      "file": "<std>/json/reader.byn",
      "line": 121,
      "column": 13,
      "operator": "statement",
      "original": "state = .objectValue",
      "mutated": ""
    },
    {
      "id": 182,
      "file": "<std>/json/reader.byn",
      "line": 128,
      "column": 14,
      "operator": "condition",
      "original": "pos >= text.length",
      "mutated": "!(pos >= text.length)"
    },
    {
      "id": 183,
      "file": "<std>/json/reader.byn",
      "line": 128,
      "column": 14,
      "operator": "boundary",
      "original": "pos >= text.length",
      "mutated": "pos > text.length"
    },
    {
      "id": 184,
      "file": "<std>/json/reader.byn",
      "line": 128,
      "column": 14,
      "operator": "relational",
      "original": "pos >= text.length",
      "mutated": "pos < text.length"
    },
    {
      "id": 185,
      "file": "<std>/json/reader.byn",
      "line": 130,
      "column": 62,
      "operator": "relational",
      "original": "b == ']'",
      "mutated": "b != ']'"
    },
    {
      "id": 186,
      "file": "<std>/json/reader.byn",
      "line": 130,
      "column": 16,
      "operator": "emptyReturn",
      "original": "close(as: .endList)",
      "mutated": "null"
    },
    {
      "id": 187,
      "file": "<std>/json/reader.byn",
      "line": 131,
      "column": 66,
      "operator": "relational",
      "original": "b == '}'",
      "mutated": "b != '}'"
    },
    {
      "id": 188,
      "file": "<std>/json/reader.byn",
      "line": 131,
      "column": 16,
      "operator": "emptyReturn",
      "original": "close(as: .endObject)",
      "mutated": "null"
    },
    {
      "id": 189,
      "file": "<std>/json/reader.byn",
      "line": 133,
      "column": 111,
      "operator": "condition",
      "original": "b != '\"'",
      "mutated": "!(b != '\"')"
    },
    {
      "id": 190,
      "file": "<std>/json/reader.byn",
      "line": 133,
      "column": 111,
      "operator": "relational",
      "original": "b != '\"'",
      "mutated": "b == '\"'"
    },
    {
      "id": 191,
      "file": "<std>/json/reader.byn",
      "line": 135,
      "column": 13,
      "operator": "statement",
      "original": "state = .objectColon",
      "mutated": ""
    },
    {
      "id": 192,
      "file": "<std>/json/reader.byn",
      "line": 136,
      "column": 20,
      "operator": "emptyReturn",
      "original": ".key(name: name)",
      "mutated": "null"
    },
    {
      "id": 193,
      "file": "<std>/json/reader.byn",
      "line": 138,
      "column": 16,
      "operator": "emptyReturn",
      "original": "try readValue()",
      "mutated": "null"
    },
    {
      "id": 194,
      "file": "<std>/json/reader.byn",
      "line": 142,
      "column": 18,
      "operator": "boundary",
      "original": "pos < text.length",
      "mutated": "pos <= text.length"
    },
    {
      "id": 195,
      "file": "<std>/json/reader.byn",
      "line": 142,
      "column": 18,
      "operator": "relational",
      "original": "pos < text.length",
      "mutated": "pos >= text.length"
    },
    {
      "id": 196,
      "file": "<std>/json/reader.byn",
      "line": 142,
      "column": 56,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 197,
      "file": "<std>/json/reader.byn",
      "line": 145,
      "column": 15,
      "operator": "condition",
      "original": "pos < text.length",
      "mutated": "!(pos < text.length)"
    },
    {
      "id": 198,
      "file": "<std>/json/reader.byn",
      "line": 145,
      "column": 15,
      "operator": "boundary",
      "original": "pos < text.length",
      "mutated": "pos <= text.length"
    },
    {
      "id": 199,
      "file": "<std>/json/reader.byn",
      "line": 145,
      "column": 15,
      "operator": "relational",
      "original": "pos < text.length",
      "mutated": "pos >= text.length"
    },
    {
      "id": 200,
      "file": "<std>/json/reader.byn",
      "line": 147,
      "column": 16,
      "operator": "condition",
      "original": "b == '\\n'",
      "mutated": "!(b == '\\n')"
    },
    {
      "id": 201,
      "file": "<std>/json/reader.byn",
      "line": 147,
      "column": 16,
      "operator": "relational",
      "original": "b == '\\n'",
      "mutated": "b != '\\n'"
    },
    {
      "id": 202,
      "file": "<std>/json/reader.byn",
      "line": 148,
      "column": 17,
      "operator": "statement",
      "original": "line += 1",
      "mutated": ""
    },
    {
      "id": 203,
      "file": "<std>/json/reader.byn",
      "line": 148,
      "column": 17,
      "operator": "arithmetic",
      "original": "line += 1",
      "mutated": "line -= 1"
    },
    {
      "id": 204,
      "file": "<std>/json/reader.byn",
      "line": 148,
      "column": 25,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 205,
      "file": "<std>/json/reader.byn",
      "line": 148,
      "column": 25,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 206,
      "file": "<std>/json/reader.byn",
      "line": 149,
      "column": 17,
      "operator": "statement",
      "original": "lineStart = pos + 1",
      "mutated": ""
    },
    {
      "id": 207,
      "file": "<std>/json/reader.byn",
      "line": 149,
      "column": 29,
      "operator": "arithmetic",
      "original": "pos + 1",
      "mutated": "pos - 1"
    },
    {
      "id": 208,
      "file": "<std>/json/reader.byn",
      "line": 149,
      "column": 35,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 209,
      "file": "<std>/json/reader.byn",
      "line": 149,
      "column": 35,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 210,
      "file": "<std>/json/reader.byn",
      "line": 150,
      "column": 23,
      "operator": "condition",
      "original": "b != ' ' && b != '\\t' && b != '\\r'",
      "mutated": "!(b != ' ' && b != '\\t' && b != '\\r')"
    },
    {
      "id": 211,
      "file": "<std>/json/reader.byn",
      "line": 150,
      "column": 23,
      "operator": "logical",
      "original": "b != ' ' && b != '\\t' && b != '\\r'",
      "mutated": "b != ' ' && b != '\\t' || b != '\\r'"
    },
    {
      "id": 212,
      "file": "<std>/json/reader.byn",
      "line": 150,
      "column": 23,
      "operator": "logical",
      "original": "b != ' ' && b != '\\t'",
      "mutated": "b != ' ' || b != '\\t'"
    },
    {
      "id": 213,
      "file": "<std>/json/reader.byn",
      "line": 150,
      "column": 23,
      "operator": "relational",
      "original": "b != ' '",
      "mutated": "b == ' '"
    },
    {
      "id": 214,
      "file": "<std>/json/reader.byn",
      "line": 150,
      "column": 35,
      "operator": "relational",
      "original": "b != '\\t'",
      "mutated": "b == '\\t'"
    },
    {
      "id": 215,
      "file": "<std>/json/reader.byn",
      "line": 150,
      "column": 48,
      "operator": "relational",
      "original": "b != '\\r'",
      "mutated": "b == '\\r'"
    },
    {
      "id": 216,
      "file": "<std>/json/reader.byn",
      "line": 153,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 217,
      "file": "<std>/json/reader.byn",
      "line": 153,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 218,
      "file": "<std>/json/reader.byn",
      "line": 153,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 219,
      "file": "<std>/json/reader.byn",
      "line": 153,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 220,
      "file": "<std>/json/reader.byn",
      "line": 158,
      "column": 29,
      "operator": "arithmetic",
      "original": "text[lineStart..at].runeCount + 1",
      "mutated": "text[lineStart..at].runeCount - 1"
    },
    {
      "id": 221,
      "file": "<std>/json/reader.byn",
      "line": 158,
      "column": 61,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 222,
      "file": "<std>/json/reader.byn",
      "line": 158,
      "column": 61,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 223,
      "file": "<std>/json/reader.byn",
      "line": 162,
      "column": 12,
      "operator": "condition",
      "original": "open.length == 0",
      "mutated": "!(open.length == 0)"
    },
    {
      "id": 224,
      "file": "<std>/json/reader.byn",
      "line": 162,
      "column": 12,
      "operator": "relational",
      "original": "open.length == 0",
      "mutated": "open.length != 0"
    },
    {
      "id": 225,
      "file": "<std>/json/reader.byn",
      "line": 162,
      "column": 27,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 226,
      "file": "<std>/json/reader.byn",
      "line": 162,
      "column": 27,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 227,
      "file": "<std>/json/reader.byn",
      "line": 163,
      "column": 13,
      "operator": "statement",
      "original": "state = .done",
      "mutated": ""
    },
    {
      "id": 228,
      "file": "<std>/json/reader.byn",
      "line": 164,
      "column": 19,
      "operator": "condition",
      "original": "open[open.length - 1]",
      "mutated": "!(open[open.length - 1])"
    },
    {
      "id": 229,
      "file": "<std>/json/reader.byn",
      "line": 164,
      "column": 24,
      "operator": "arithmetic",
      "original": "open.length - 1",
      "mutated": "open.length + 1"
    },
    {
      "id": 230,
      "file": "<std>/json/reader.byn",
      "line": 164,
      "column": 38,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 231,
      "file": "<std>/json/reader.byn",
      "line": 164,
      "column": 38,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 232,
      "file": "<std>/json/reader.byn",
      "line": 165,
      "column": 13,
      "operator": "statement",
      "original": "state = .objectNext",
      "mutated": ""
    },
    {
      "id": 233,
      "file": "<std>/json/reader.byn",
      "line": 167,
      "column": 13,
      "operator": "statement",
      "original": "state = .listNext",
      "mutated": ""
    },
    {
      "id": 234,
      "file": "<std>/json/reader.byn",
      "line": 172,
      "column": 9,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 235,
      "file": "<std>/json/reader.byn",
      "line": 172,
      "column": 9,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 236,
      "file": "<std>/json/reader.byn",
      "line": 172,
      "column": 16,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 237,
      "file": "<std>/json/reader.byn",
      "line": 172,
      "column": 16,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 238,
      "file": "<std>/json/reader.byn",
      "line": 174,
      "column": 9,
      "operator": "statement",
      "original": "finishValue()",
      "mutated": ""
    },
    {
      "id": 239,
      "file": "<std>/json/reader.byn",
      "line": 179,
      "column": 74,
      "operator": "condition",
      "original": "open.length >= maxDepth",
      "mutated": "!(open.length >= maxDepth)"
    },
    {
      "id": 240,
      "file": "<std>/json/reader.byn",
      "line": 179,
      "column": 74,
      "operator": "boundary",
      "original": "open.length >= maxDepth",
      "mutated": "open.length > maxDepth"
    },
    {
      "id": 241,
      "file": "<std>/json/reader.byn",
      "line": 179,
      "column": 74,
      "operator": "relational",
      "original": "open.length >= maxDepth",
      "mutated": "open.length < maxDepth"
    },
    {
      "id": 242,
      "file": "<std>/json/reader.byn",
      "line": 180,
      "column": 9,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 243,
      "file": "<std>/json/reader.byn",
      "line": 180,
      "column": 9,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 244,
      "file": "<std>/json/reader.byn",
      "line": 180,
      "column": 16,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 245,
      "file": "<std>/json/reader.byn",
      "line": 180,
      "column": 16,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 246,
      "file": "<std>/json/reader.byn",
      "line": 181,
      "column": 9,
      "operator": "statement",
      "original": "open.append(object)",
      "mutated": ""
    },
    {
      "id": 247,
      "file": "<std>/json/reader.byn",
      "line": 182,
      "column": 9,
      "operator": "statement",
      "original": "state = object ? .objectFirst : .listFirst",
      "mutated": ""
    },
    {
      "id": 248,
      "file": "<std>/json/reader.byn",
      "line": 188,
      "column": 51,
      "operator": "condition",
      "original": "b == '{'",
      "mutated": "!(b == '{')"
    },
    {
      "id": 249,
      "file": "<std>/json/reader.byn",
      "line": 188,
      "column": 51,
      "operator": "relational",
      "original": "b == '{'",
      "mutated": "b != '{'"
    },
    {
      "id": 250,
      "file": "<std>/json/reader.byn",
      "line": 188,
      "column": 42,
      "operator": "bool",
      "original": "true",
      "mutated": "false"
    },
    {
      "id": 251,
      "file": "<std>/json/reader.byn",
      "line": 189,
      "column": 52,
      "operator": "condition",
      "original": "b == '['",
      "mutated": "!(b == '[')"
    },
    {
      "id": 252,
      "file": "<std>/json/reader.byn",
      "line": 189,
      "column": 52,
      "operator": "relational",
      "original": "b == '['",
      "mutated": "b != '['"
    },
    {
      "id": 253,
      "file": "<std>/json/reader.byn",
      "line": 189,
      "column": 42,
      "operator": "bool",
      "original": "false",
      "mutated": "true"
    },
    {
      "id": 254,
      "file": "<std>/json/reader.byn",
      "line": 190,
      "column": 12,
      "operator": "condition",
      "original": "b == '\"'",
      "mutated": "!(b == '\"')"
    },
    {
      "id": 255,
      "file": "<std>/json/reader.byn",
      "line": 190,
      "column": 12,
      "operator": "relational",
      "original": "b == '\"'",
      "mutated": "b != '\"'"
    },
    {
      "id": 256,
      "file": "<std>/json/reader.byn",
      "line": 192,
      "column": 13,
      "operator": "statement",
      "original": "finishValue()",
      "mutated": ""
    },
    {
      "id": 257,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 36,
      "operator": "condition",
      "original": "b == '-' || (b >= '0' && b <= '9')",
      "mutated": "!(b == '-' || (b >= '0' && b <= '9'))"
    },
    {
      "id": 258,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 36,
      "operator": "logical",
      "original": "b == '-' || (b >= '0' && b <= '9')",
      "mutated": "b == '-' && (b >= '0' && b <= '9')"
    },
    {
      "id": 259,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 36,
      "operator": "relational",
      "original": "b == '-'",
      "mutated": "b != '-'"
    },
    {
      "id": 260,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 49,
      "operator": "logical",
      "original": "b >= '0' && b <= '9'",
      "mutated": "b >= '0' || b <= '9'"
    },
    {
      "id": 261,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 49,
      "operator": "boundary",
      "original": "b >= '0'",
      "mutated": "b > '0'"
    },
    {
      "id": 262,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 49,
      "operator": "relational",
      "original": "b >= '0'",
      "mutated": "b < '0'"
    },
    {
      "id": 263,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 61,
      "operator": "boundary",
      "original": "b <= '9'",
      "mutated": "b < '9'"
    },
    {
      "id": 264,
      "file": "<std>/json/reader.byn",
      "line": 195,
      "column": 61,
      "operator": "relational",
      "original": "b <= '9'",
      "mutated": "b > '9'"
    },
    {
      "id": 265,
      "file": "<std>/json/reader.byn",
      "line": 196,
      "column": 12,
      "operator": "condition",
      "original": "literal(\"true\")",
      "mutated": "!(literal(\"true\"))"
    },
    {
      "id": 266,
      "file": "<std>/json/reader.byn",
      "line": 197,
      "column": 13,
      "operator": "statement",
      "original": "finishValue()",
      "mutated": ""
    },
    {
      "id": 267,
      "file": "<std>/json/reader.byn",
      "line": 198,
      "column": 33,
      "operator": "bool",
      "original": "true",
      "mutated": "false"
    },
    {
      "id": 268,
      "file": "<std>/json/reader.byn",
      "line": 200,
      "column": 12,
      "operator": "condition",
      "original": "literal(\"false\")",
      "mutated": "!(literal(\"false\"))"
    },
    {
      "id": 269,
      "file": "<std>/json/reader.byn",
      "line": 201,
      "column": 13,
      "operator": "statement",
      "original": "finishValue()",
      "mutated": ""
    },
    {
      "id": 270,
      "file": "<std>/json/reader.byn",
      "line": 202,
      "column": 33,
      "operator": "bool",
      "original": "false",
      "mutated": "true"
    },
    {
      "id": 271,
      "file": "<std>/json/reader.byn",
      "line": 204,
      "column": 12,
      "operator": "condition",
      "original": "literal(\"null\")",
      "mutated": "!(literal(\"null\"))"
    },
    {
      "id": 272,
      "file": "<std>/json/reader.byn",
      "line": 205,
      "column": 13,
      "operator": "statement",
      "original": "finishValue()",
      "mutated": ""
    },
    {
      "id": 273,
      "file": "<std>/json/reader.byn",
      "line": 213,
      "column": 25,
      "operator": "condition",
      "original": "!text[pos..].startsWith(word)",
      "mutated": "!(!text[pos..].startsWith(word))"
    },
    {
      "id": 274,
      "file": "<std>/json/reader.byn",
      "line": 213,
      "column": 16,
      "operator": "bool",
      "original": "false",
      "mutated": "true"
    },
    {
      "id": 275,
      "file": "<std>/json/reader.byn",
      "line": 214,
      "column": 9,
      "operator": "statement",
      "original": "pos += word.length",
      "mutated": ""
    },
    {
      "id": 276,
      "file": "<std>/json/reader.byn",
      "line": 214,
      "column": 9,
      "operator": "arithmetic",
      "original": "pos += word.length",
      "mutated": "pos -= word.length"
    },
    {
      "id": 277,
      "file": "<std>/json/reader.byn",
      "line": 215,
      "column": 16,
      "operator": "emptyReturn",
      "original": "true",
      "mutated": "false"
    },
    {
      "id": 278,
      "file": "<std>/json/reader.byn",
      "line": 215,
      "column": 16,
      "operator": "bool",
      "original": "true",
      "mutated": "false"
    },
    {
      "id": 279,
      "file": "<std>/json/reader.byn",
      "line": 221,
      "column": 12,
      "operator": "condition",
      "original": "peek() == '-'",
      "mutated": "!(peek() == '-')"
    },
    {
      "id": 280,
      "file": "<std>/json/reader.byn",
      "line": 221,
      "column": 12,
      "operator": "relational",
      "original": "peek() == '-'",
      "mutated": "peek() != '-'"
    },
    {
      "id": 281,
      "file": "<std>/json/reader.byn",
      "line": 222,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 282,
      "file": "<std>/json/reader.byn",
      "line": 222,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 283,
      "file": "<std>/json/reader.byn",
      "line": 222,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 284,
      "file": "<std>/json/reader.byn",
      "line": 222,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 285,
      "file": "<std>/json/reader.byn",
      "line": 224,
      "column": 12,
      "operator": "condition",
      "original": "peek() == '0'",
      "mutated": "!(peek() == '0')"
    },
    {
      "id": 286,
      "file": "<std>/json/reader.byn",
      "line": 224,
      "column": 12,
      "operator": "relational",
      "original": "peek() == '0'",
      "mutated": "peek() != '0'"
    },
    {
      "id": 287,
      "file": "<std>/json/reader.byn",
      "line": 225,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 288,
      "file": "<std>/json/reader.byn",
      "line": 225,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 289,
      "file": "<std>/json/reader.byn",
      "line": 225,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 290,
      "file": "<std>/json/reader.byn",
      "line": 225,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 291,
      "file": "<std>/json/reader.byn",
      "line": 231,
      "column": 18,
      "operator": "condition",
      "original": "isDigit(peek())",
      "mutated": "!(isDigit(peek()))"
    },
    {
      "id": 292,
      "file": "<std>/json/reader.byn",
      "line": 232,
      "column": 19,
      "operator": "condition",
      "original": "isDigit(peek())",
      "mutated": "!(isDigit(peek()))"
    },
    {
      "id": 293,
      "file": "<std>/json/reader.byn",
      "line": 233,
      "column": 19,
      "operator": "condition",
      "original": "isDigit(peek())",
      "mutated": "!(isDigit(peek()))"
    },
    {
      "id": 294,
      "file": "<std>/json/reader.byn",
      "line": 234,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 295,
      "file": "<std>/json/reader.byn",
      "line": 234,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 296,
      "file": "<std>/json/reader.byn",
      "line": 234,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 297,
      "file": "<std>/json/reader.byn",
      "line": 234,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 298,
      "file": "<std>/json/reader.byn",
      "line": 239,
      "column": 12,
      "operator": "condition",
      "original": "peek() == '.'",
      "mutated": "!(peek() == '.')"
    },
    {
      "id": 299,
      "file": "<std>/json/reader.byn",
      "line": 239,
      "column": 12,
      "operator": "relational",
      "original": "peek() == '.'",
      "mutated": "peek() != '.'"
    },
    {
      "id": 300,
      "file": "<std>/json/reader.byn",
      "line": 240,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 301,
      "file": "<std>/json/reader.byn",
      "line": 240,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 302,
      "file": "<std>/json/reader.byn",
      "line": 240,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 303,
      "file": "<std>/json/reader.byn",
      "line": 240,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 304,
      "file": "<std>/json/reader.byn",
      "line": 246,
      "column": 18,
      "operator": "condition",
      "original": "!isDigit(peek())",
      "mutated": "!(!isDigit(peek()))"
    },
    {
      "id": 305,
      "file": "<std>/json/reader.byn",
      "line": 247,
      "column": 19,
      "operator": "condition",
      "original": "isDigit(peek())",
      "mutated": "!(isDigit(peek()))"
    },
    {
      "id": 306,
      "file": "<std>/json/reader.byn",
      "line": 248,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 307,
      "file": "<std>/json/reader.byn",
      "line": 248,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 308,
      "file": "<std>/json/reader.byn",
      "line": 248,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 309,
      "file": "<std>/json/reader.byn",
      "line": 248,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 310,
      "file": "<std>/json/reader.byn",
      "line": 251,
      "column": 12,
      "operator": "condition",
      "original": "peek() == 'e' || peek() == 'E'",
      "mutated": "!(peek() == 'e' || peek() == 'E')"
    },
    {
      "id": 311,
      "file": "<std>/json/reader.byn",
      "line": 251,
      "column": 12,
      "operator": "logical",
      "original": "peek() == 'e' || peek() == 'E'",
      "mutated": "peek() == 'e' && peek() == 'E'"
    },
    {
      "id": 312,
      "file": "<std>/json/reader.byn",
      "line": 251,
      "column": 12,
      "operator": "relational",
      "original": "peek() == 'e'",
      "mutated": "peek() != 'e'"
    },
    {
      "id": 313,
      "file": "<std>/json/reader.byn",
      "line": 251,
      "column": 29,
      "operator": "relational",
      "original": "peek() == 'E'",
      "mutated": "peek() != 'E'"
    },
    {
      "id": 314,
      "file": "<std>/json/reader.byn",
      "line": 252,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 315,
      "file": "<std>/json/reader.byn",
      "line": 252,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 316,
      "file": "<std>/json/reader.byn",
      "line": 252,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 317,
      "file": "<std>/json/reader.byn",
      "line": 252,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 318,
      "file": "<std>/json/reader.byn",
      "line": 253,
      "column": 16,
      "operator": "condition",
      "original": "peek() == '+' || peek() == '-'",
      "mutated": "!(peek() == '+' || peek() == '-')"
    },
    {
      "id": 319,
      "file": "<std>/json/reader.byn",
      "line": 253,
      "column": 16,
      "operator": "logical",
      "original": "peek() == '+' || peek() == '-'",
      "mutated": "peek() == '+' && peek() == '-'"
    },
    {
      "id": 320,
      "file": "<std>/json/reader.byn",
      "line": 253,
      "column": 16,
      "operator": "relational",
      "original": "peek() == '+'",
      "mutated": "peek() != '+'"
    },
    {
      "id": 321,
      "file": "<std>/json/reader.byn",
      "line": 253,
      "column": 33,
      "operator": "relational",
      "original": "peek() == '-'",
      "mutated": "peek() != '-'"
    },
    {
      "id": 322,
      "file": "<std>/json/reader.byn",
      "line": 254,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 323,
      "file": "<std>/json/reader.byn",
      "line": 254,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 324,
      "file": "<std>/json/reader.byn",
      "line": 254,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 325,
      "file": "<std>/json/reader.byn",
      "line": 254,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 326,
      "file": "<std>/json/reader.byn",
      "line": 261,
      "column": 18,
      "operator": "condition",
      "original": "!isDigit(peek())",
      "mutated": "!(!isDigit(peek()))"
    },
    {
      "id": 327,
      "file": "<std>/json/reader.byn",
      "line": 262,
      "column": 19,
      "operator": "condition",
      "original": "isDigit(peek())",
      "mutated": "!(isDigit(peek()))"
    },
    {
      "id": 328,
      "file": "<std>/json/reader.byn",
      "line": 263,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 329,
      "file": "<std>/json/reader.byn",
      "line": 263,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 330,
      "file": "<std>/json/reader.byn",
      "line": 263,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 331,
      "file": "<std>/json/reader.byn",
      "line": 263,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 332,
      "file": "<std>/json/reader.byn",
      "line": 269,
      "column": 9,
      "operator": "statement",
      "original": "finishValue()",
      "mutated": ""
    },
    {
      "id": 333,
      "file": "<std>/json/reader.byn",
      "line": 276,
      "column": 9,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 334,
      "file": "<std>/json/reader.byn",
      "line": 276,
      "column": 9,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 335,
      "file": "<std>/json/reader.byn",
      "line": 276,
      "column": 16,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 336,
      "file": "<std>/json/reader.byn",
      "line": 276,
      "column": 16,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 337,
      "file": "<std>/json/reader.byn",
      "line": 278,
      "column": 23,
      "operator": "bool",
      "original": "false",
      "mutated": "true"
    },
    {
      "id": 338,
      "file": "<std>/json/reader.byn",
      "line": 286,
      "column": 18,
      "operator": "condition",
      "original": "pos >= text.length",
      "mutated": "!(pos >= text.length)"
    },
    {
      "id": 339,
      "file": "<std>/json/reader.byn",
      "line": 286,
      "column": 18,
      "operator": "boundary",
      "original": "pos >= text.length",
      "mutated": "pos > text.length"
    },
    {
      "id": 340,
      "file": "<std>/json/reader.byn",
      "line": 286,
      "column": 18,
      "operator": "relational",
      "original": "pos >= text.length",
      "mutated": "pos < text.length"
    },
    {
      "id": 341,
      "file": "<std>/json/reader.byn",
      "line": 288,
      "column": 16,
      "operator": "condition",
      "original": "b == '\"'",
      "mutated": "!(b == '\"')"
    },
    {
      "id": 342,
      "file": "<std>/json/reader.byn",
      "line": 288,
      "column": 16,
      "operator": "relational",
      "original": "b == '\"'",
      "mutated": "b != '\"'"
    },
    {
      "id": 343,
      "file": "<std>/json/reader.byn",
      "line": 289,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 344,
      "file": "<std>/json/reader.byn",
      "line": 289,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 345,
      "file": "<std>/json/reader.byn",
      "line": 289,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 346,
      "file": "<std>/json/reader.byn",
      "line": 289,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 347,
      "file": "<std>/json/reader.byn",
      "line": 290,
      "column": 46,
      "operator": "condition",
      "original": "!escaped",
      "mutated": "!(!escaped)"
    },
    {
      "id": 348,
      "file": "<std>/json/reader.byn",
      "line": 290,
      "column": 24,
      "operator": "emptyReturn",
      "original": "text[run..pos - 1]",
      "mutated": "\"\""
    },
    {
      "id": 349,
      "file": "<std>/json/reader.byn",
      "line": 290,
      "column": 34,
      "operator": "arithmetic",
      "original": "pos - 1",
      "mutated": "pos + 1"
    },
    {
      "id": 350,
      "file": "<std>/json/reader.byn",
      "line": 290,
      "column": 40,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 351,
      "file": "<std>/json/reader.byn",
      "line": 290,
      "column": 40,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 352,
      "file": "<std>/json/reader.byn",
      "line": 291,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(text[run..pos - 1])",
      "mutated": ""
    },
    {
      "id": 353,
      "file": "<std>/json/reader.byn",
      "line": 291,
      "column": 37,
      "operator": "arithmetic",
      "original": "pos - 1",
      "mutated": "pos + 1"
    },
    {
      "id": 354,
      "file": "<std>/json/reader.byn",
      "line": 291,
      "column": 43,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 355,
      "file": "<std>/json/reader.byn",
      "line": 291,
      "column": 43,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 356,
      "file": "<std>/json/reader.byn",
      "line": 292,
      "column": 24,
      "operator": "emptyReturn",
      "original": "$\"{sb.finish()}\"",
      "mutated": "\"\""
    },
    {
      "id": 357,
      "file": "<std>/json/reader.byn",
      "line": 299,
      "column": 18,
      "operator": "condition",
      "original": "b < 0x20",
      "mutated": "!(b < 0x20)"
    },
    {
      "id": 358,
      "file": "<std>/json/reader.byn",
      "line": 299,
      "column": 18,
      "operator": "boundary",
      "original": "b < 0x20",
      "mutated": "b <= 0x20"
    },
    {
      "id": 359,
      "file": "<std>/json/reader.byn",
      "line": 299,
      "column": 18,
      "operator": "relational",
      "original": "b < 0x20",
      "mutated": "b >= 0x20"
    },
    {
      "id": 360,
      "file": "<std>/json/reader.byn",
      "line": 299,
      "column": 22,
      "operator": "literal",
      "original": "0x20",
      "mutated": "33"
    },
    {
      "id": 361,
      "file": "<std>/json/reader.byn",
      "line": 299,
      "column": 22,
      "operator": "literal",
      "original": "0x20",
      "mutated": "31"
    },
    {
      "id": 362,
      "file": "<std>/json/reader.byn",
      "line": 300,
      "column": 16,
      "operator": "condition",
      "original": "b != '\\\\'",
      "mutated": "!(b != '\\\\')"
    },
    {
      "id": 363,
      "file": "<std>/json/reader.byn",
      "line": 300,
      "column": 16,
      "operator": "relational",
      "original": "b != '\\\\'",
      "mutated": "b == '\\\\'"
    },
    {
      "id": 364,
      "file": "<std>/json/reader.byn",
      "line": 301,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 365,
      "file": "<std>/json/reader.byn",
      "line": 301,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 366,
      "file": "<std>/json/reader.byn",
      "line": 301,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 367,
      "file": "<std>/json/reader.byn",
      "line": 301,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 368,
      "file": "<std>/json/reader.byn",
      "line": 304,
      "column": 13,
      "operator": "statement",
      "original": "escaped = true",
      "mutated": ""
    },
    {
      "id": 369,
      "file": "<std>/json/reader.byn",
      "line": 304,
      "column": 23,
      "operator": "bool",
      "original": "true",
      "mutated": "false"
    },
    {
      "id": 370,
      "file": "<std>/json/reader.byn",
      "line": 305,
      "column": 13,
      "operator": "statement",
      "original": "sb.append(text[run..pos])",
      "mutated": ""
    },
    {
      "id": 371,
      "file": "<std>/json/reader.byn",
      "line": 307,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 372,
      "file": "<std>/json/reader.byn",
      "line": 307,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 373,
      "file": "<std>/json/reader.byn",
      "line": 307,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 374,
      "file": "<std>/json/reader.byn",
      "line": 307,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 375,
      "file": "<std>/json/reader.byn",
      "line": 309,
      "column": 16,
      "operator": "condition",
      "original": "e == '\"' || e == '\\\\' || e == '/'",
      "mutated": "!(e == '\"' || e == '\\\\' || e == '/')"
    },
    {
      "id": 376,
      "file": "<std>/json/reader.byn",
      "line": 309,
      "column": 16,
      "operator": "logical",
      "original": "e == '\"' || e == '\\\\' || e == '/'",
      "mutated": "e == '\"' || e == '\\\\' && e == '/'"
    },
    {
      "id": 377,
      "file": "<std>/json/reader.byn",
      "line": 309,
      "column": 16,
      "operator": "logical",
      "original": "e == '\"' || e == '\\\\'",
      "mutated": "e == '\"' && e == '\\\\'"
    },
    {
      "id": 378,
      "file": "<std>/json/reader.byn",
      "line": 309,
      "column": 16,
      "operator": "relational",
      "original": "e == '\"'",
      "mutated": "e != '\"'"
    },
    {
      "id": 379,
      "file": "<std>/json/reader.byn",
      "line": 309,
      "column": 28,
      "operator": "relational",
      "original": "e == '\\\\'",
      "mutated": "e != '\\\\'"
    },
    {
      "id": 380,
      "file": "<std>/json/reader.byn",
      "line": 309,
      "column": 41,
      "operator": "relational",
      "original": "e == '/'",
      "mutated": "e != '/'"
    },
    {
      "id": 381,
      "file": "<std>/json/reader.byn",
      "line": 310,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(text[pos..pos + 1])",
      "mutated": ""
    },
    {
      "id": 382,
      "file": "<std>/json/reader.byn",
      "line": 310,
      "column": 37,
      "operator": "arithmetic",
      "original": "pos + 1",
      "mutated": "pos - 1"
    },
    {
      "id": 383,
      "file": "<std>/json/reader.byn",
      "line": 310,
      "column": 43,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 384,
      "file": "<std>/json/reader.byn",
      "line": 310,
      "column": 43,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 385,
      "file": "<std>/json/reader.byn",
      "line": 311,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 386,
      "file": "<std>/json/reader.byn",
      "line": 311,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 387,
      "file": "<std>/json/reader.byn",
      "line": 311,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 388,
      "file": "<std>/json/reader.byn",
      "line": 311,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 389,
      "file": "<std>/json/reader.byn",
      "line": 312,
      "column": 23,
      "operator": "condition",
      "original": "e == 'b'",
      "mutated": "!(e == 'b')"
    },
    {
      "id": 390,
      "file": "<std>/json/reader.byn",
      "line": 312,
      "column": 23,
      "operator": "relational",
      "original": "e == 'b'",
      "mutated": "e != 'b'"
    },
    {
      "id": 391,
      "file": "<std>/json/reader.byn",
      "line": 313,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"\\u{8}\")",
      "mutated": ""
    },
    {
      "id": 392,
      "file": "<std>/json/reader.byn",
      "line": 314,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 393,
      "file": "<std>/json/reader.byn",
      "line": 314,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 394,
      "file": "<std>/json/reader.byn",
      "line": 314,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 395,
      "file": "<std>/json/reader.byn",
      "line": 314,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 396,
      "file": "<std>/json/reader.byn",
      "line": 315,
      "column": 23,
      "operator": "condition",
      "original": "e == 'f'",
      "mutated": "!(e == 'f')"
    },
    {
      "id": 397,
      "file": "<std>/json/reader.byn",
      "line": 315,
      "column": 23,
      "operator": "relational",
      "original": "e == 'f'",
      "mutated": "e != 'f'"
    },
    {
      "id": 398,
      "file": "<std>/json/reader.byn",
      "line": 316,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"\\u{C}\")",
      "mutated": ""
    },
    {
      "id": 399,
      "file": "<std>/json/reader.byn",
      "line": 317,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 400,
      "file": "<std>/json/reader.byn",
      "line": 317,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 401,
      "file": "<std>/json/reader.byn",
      "line": 317,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 402,
      "file": "<std>/json/reader.byn",
      "line": 317,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 403,
      "file": "<std>/json/reader.byn",
      "line": 318,
      "column": 23,
      "operator": "condition",
      "original": "e == 'n'",
      "mutated": "!(e == 'n')"
    },
    {
      "id": 404,
      "file": "<std>/json/reader.byn",
      "line": 318,
      "column": 23,
      "operator": "relational",
      "original": "e == 'n'",
      "mutated": "e != 'n'"
    },
    {
      "id": 405,
      "file": "<std>/json/reader.byn",
      "line": 319,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"\\n\")",
      "mutated": ""
    },
    {
      "id": 406,
      "file": "<std>/json/reader.byn",
      "line": 320,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 407,
      "file": "<std>/json/reader.byn",
      "line": 320,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 408,
      "file": "<std>/json/reader.byn",
      "line": 320,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 409,
      "file": "<std>/json/reader.byn",
      "line": 320,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 410,
      "file": "<std>/json/reader.byn",
      "line": 321,
      "column": 23,
      "operator": "condition",
      "original": "e == 'r'",
      "mutated": "!(e == 'r')"
    },
    {
      "id": 411,
      "file": "<std>/json/reader.byn",
      "line": 321,
      "column": 23,
      "operator": "relational",
      "original": "e == 'r'",
      "mutated": "e != 'r'"
    },
    {
      "id": 412,
      "file": "<std>/json/reader.byn",
      "line": 322,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"\\r\")",
      "mutated": ""
    },
    {
      "id": 413,
      "file": "<std>/json/reader.byn",
      "line": 323,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 414,
      "file": "<std>/json/reader.byn",
      "line": 323,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 415,
      "file": "<std>/json/reader.byn",
      "line": 323,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 416,
      "file": "<std>/json/reader.byn",
      "line": 323,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 417,
      "file": "<std>/json/reader.byn",
      "line": 324,
      "column": 23,
      "operator": "condition",
      "original": "e == 't'",
      "mutated": "!(e == 't')"
    },
    {
      "id": 418,
      "file": "<std>/json/reader.byn",
      "line": 324,
      "column": 23,
      "operator": "relational",
      "original": "e == 't'",
      "mutated": "e != 't'"
    },
    {
      "id": 419,
      "file": "<std>/json/reader.byn",
      "line": 325,
      "column": 17,
      "operator": "statement",
      "original": "sb.append(\"\\t\")",
      "mutated": ""
    },
    {
      "id": 420,
      "file": "<std>/json/reader.byn",
      "line": 326,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 421,
      "file": "<std>/json/reader.byn",
      "line": 326,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 422,
      "file": "<std>/json/reader.byn",
      "line": 326,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 423,
      "file": "<std>/json/reader.byn",
      "line": 326,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 424,
      "file": "<std>/json/reader.byn",
      "line": 327,
      "column": 23,
      "operator": "condition",
      "original": "e == 'u'",
      "mutated": "!(e == 'u')"
    },
    {
      "id": 425,
      "file": "<std>/json/reader.byn",
      "line": 327,
      "column": 23,
      "operator": "relational",
      "original": "e == 'u'",
      "mutated": "e != 'u'"
    },
    {
      "id": 426,
      "file": "<std>/json/reader.byn",
      "line": 328,
      "column": 17,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 427,
      "file": "<std>/json/reader.byn",
      "line": 328,
      "column": 17,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 428,
      "file": "<std>/json/reader.byn",
      "line": 328,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 429,
      "file": "<std>/json/reader.byn",
      "line": 328,
      "column": 24,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 430,
      "file": "<std>/json/reader.byn",
      "line": 336,
      "column": 26,
      "operator": "condition",
      "original": "!text[pos..].startsWith(\"\\\\u\")",
      "mutated": "!(!text[pos..].startsWith(\"\\\\u\"))"
    },
    {
      "id": 431,
      "file": "<std>/json/reader.byn",
      "line": 338,
      "column": 21,
      "operator": "statement",
      "original": "pos += 2",
      "mutated": ""
    },
    {
      "id": 432,
      "file": "<std>/json/reader.byn",
      "line": 338,
      "column": 21,
      "operator": "arithmetic",
      "original": "pos += 2",
      "mutated": "pos -= 2"
    },
    {
      "id": 433,
      "file": "<std>/json/reader.byn",
      "line": 338,
      "column": 28,
      "operator": "literal",
      "original": "2",
      "mutated": "3"
    },
    {
      "id": 434,
      "file": "<std>/json/reader.byn",
      "line": 338,
      "column": 28,
      "operator": "literal",
      "original": "2",
      "mutated": "1"
    },
    {
      "id": 435,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 21,
      "operator": "statement",
      "original": "cp = 0x10000 + (cp - 0xD800) * 0x400 + (low - 0xDC00)",
      "mutated": ""
    },
    {
      "id": 436,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 26,
      "operator": "arithmetic",
      "original": "0x10000 + (cp - 0xD800) * 0x400 + (low - 0xDC00)",
      "mutated": "0x10000 + (cp - 0xD800) * 0x400 - (low - 0xDC00)"
    },
    {
      "id": 437,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 26,
      "operator": "arithmetic",
      "original": "0x10000 + (cp - 0xD800) * 0x400",
      "mutated": "0x10000 - (cp - 0xD800) * 0x400"
    },
    {
      "id": 438,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 26,
      "operator": "literal",
      "original": "0x10000",
      "mutated": "65537"
    },
    {
      "id": 439,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 26,
      "operator": "literal",
      "original": "0x10000",
      "mutated": "65535"
    },
    {
      "id": 440,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 36,
      "operator": "arithmetic",
      "original": "(cp - 0xD800) * 0x400",
      "mutated": "(cp - 0xD800) / 0x400"
    },
    {
      "id": 441,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 37,
      "operator": "arithmetic",
      "original": "cp - 0xD800",
      "mutated": "cp + 0xD800"
    },
    {
      "id": 442,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 42,
      "operator": "literal",
      "original": "0xD800",
      "mutated": "55297"
    },
    {
      "id": 443,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 42,
      "operator": "literal",
      "original": "0xD800",
      "mutated": "55295"
    },
    {
      "id": 444,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 52,
      "operator": "literal",
      "original": "0x400",
      "mutated": "1025"
    },
    {
      "id": 445,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 52,
      "operator": "literal",
      "original": "0x400",
      "mutated": "1023"
    },
    {
      "id": 446,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 61,
      "operator": "arithmetic",
      "original": "low - 0xDC00",
      "mutated": "low + 0xDC00"
    },
    {
      "id": 447,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 67,
      "operator": "literal",
      "original": "0xDC00",
      "mutated": "56321"
    },
    {
      "id": 448,
      "file": "<std>/json/reader.byn",
      "line": 347,
      "column": 67,
      "operator": "literal",
      "original": "0xDC00",
      "mutated": "56319"
    },
    {
      "id": 449,
      "file": "<std>/json/reader.byn",
      "line": 351,
      "column": 17,
      "operator": "statement",
      "original": "sb.append($\"{rune(cp)}\")",
      "mutated": ""
    },
    {
      "id": 450,
      "file": "<std>/json/reader.byn",
      "line": 355,
      "column": 13,
      "operator": "statement",
      "original": "run = pos",
      "mutated": ""
    },
    {
      "id": 451,
      "file": "<std>/json/reader.byn",
      "line": 361,
      "column": 25,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 452,
      "file": "<std>/json/reader.byn",
      "line": 362,
      "column": 18,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 453,
      "file": "<std>/json/reader.byn",
      "line": 362,
      "column": 18,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 454,
      "file": "<std>/json/reader.byn",
      "line": 362,
      "column": 21,
      "operator": "literal",
      "original": "4",
      "mutated": "5"
    },
    {
      "id": 455,
      "file": "<std>/json/reader.byn",
      "line": 362,
      "column": 21,
      "operator": "literal",
      "original": "4",
      "mutated": "3"
    },
    {
      "id": 456,
      "file": "<std>/json/reader.byn",
      "line": 364,
      "column": 25,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 457,
      "file": "<std>/json/reader.byn",
      "line": 365,
      "column": 16,
      "operator": "condition",
      "original": "b >= '0' && b <= '9'",
      "mutated": "!(b >= '0' && b <= '9')"
    },
    {
      "id": 458,
      "file": "<std>/json/reader.byn",
      "line": 365,
      "column": 16,
      "operator": "logical",
      "original": "b >= '0' && b <= '9'",
      "mutated": "b >= '0' || b <= '9'"
    },
    {
      "id": 459,
      "file": "<std>/json/reader.byn",
      "line": 365,
      "column": 16,
      "operator": "boundary",
      "original": "b >= '0'",
      "mutated": "b > '0'"
    },
    {
      "id": 460,
      "file": "<std>/json/reader.byn",
      "line": 365,
      "column": 16,
      "operator": "relational",
      "original": "b >= '0'",
      "mutated": "b < '0'"
    },
    {
      "id": 461,
      "file": "<std>/json/reader.byn",
      "line": 365,
      "column": 28,
      "operator": "boundary",
      "original": "b <= '9'",
      "mutated": "b < '9'"
    },
    {
      "id": 462,
      "file": "<std>/json/reader.byn",
      "line": 365,
      "column": 28,
      "operator": "relational",
      "original": "b <= '9'",
      "mutated": "b > '9'"
    },
    {
      "id": 463,
      "file": "<std>/json/reader.byn",
      "line": 366,
      "column": 17,
      "operator": "statement",
      "original": "d = u32(b - '0')",
      "mutated": ""
    },
    {
      "id": 464,
      "file": "<std>/json/reader.byn",
      "line": 366,
      "column": 25,
      "operator": "arithmetic",
      "original": "b - '0'",
      "mutated": "b + '0'"
    },
    {
      "id": 465,
      "file": "<std>/json/reader.byn",
      "line": 367,
      "column": 23,
      "operator": "condition",
      "original": "b >= 'a' && b <= 'f'",
      "mutated": "!(b >= 'a' && b <= 'f')"
    },
    {
      "id": 466,
      "file": "<std>/json/reader.byn",
      "line": 367,
      "column": 23,
      "operator": "logical",
      "original": "b >= 'a' && b <= 'f'",
      "mutated": "b >= 'a' || b <= 'f'"
    },
    {
      "id": 467,
      "file": "<std>/json/reader.byn",
      "line": 367,
      "column": 23,
      "operator": "boundary",
      "original": "b >= 'a'",
      "mutated": "b > 'a'"
    },
    {
      "id": 468,
      "file": "<std>/json/reader.byn",
      "line": 367,
      "column": 23,
      "operator": "relational",
      "original": "b >= 'a'",
      "mutated": "b < 'a'"
    },
    {
      "id": 469,
      "file": "<std>/json/reader.byn",
      "line": 367,
      "column": 35,
      "operator": "boundary",
      "original": "b <= 'f'",
      "mutated": "b < 'f'"
    },
    {
      "id": 470,
      "file": "<std>/json/reader.byn",
      "line": 367,
      "column": 35,
      "operator": "relational",
      "original": "b <= 'f'",
      "mutated": "b > 'f'"
    },
    {
      "id": 471,
      "file": "<std>/json/reader.byn",
      "line": 368,
      "column": 17,
      "operator": "statement",
      "original": "d = u32(b - 'a') + 10",
      "mutated": ""
    },
    {
      "id": 472,
      "file": "<std>/json/reader.byn",
      "line": 368,
      "column": 21,
      "operator": "arithmetic",
      "original": "u32(b - 'a') + 10",
      "mutated": "u32(b - 'a') - 10"
    },
    {
      "id": 473,
      "file": "<std>/json/reader.byn",
      "line": 368,
      "column": 25,
      "operator": "arithmetic",
      "original": "b - 'a'",
      "mutated": "b + 'a'"
    },
    {
      "id": 474,
      "file": "<std>/json/reader.byn",
      "line": 368,
      "column": 36,
      "operator": "literal",
      "original": "10",
      "mutated": "11"
    },
    {
      "id": 475,
      "file": "<std>/json/reader.byn",
      "line": 368,
      "column": 36,
      "operator": "literal",
      "original": "10",
      "mutated": "9"
    },
    {
      "id": 476,
      "file": "<std>/json/reader.byn",
      "line": 369,
      "column": 23,
      "operator": "condition",
      "original": "b >= 'A' && b <= 'F'",
      "mutated": "!(b >= 'A' && b <= 'F')"
    },
    {
      "id": 477,
      "file": "<std>/json/reader.byn",
      "line": 369,
      "column": 23,
      "operator": "logical",
      "original": "b >= 'A' && b <= 'F'",
      "mutated": "b >= 'A' || b <= 'F'"
    },
    {
      "id": 478,
      "file": "<std>/json/reader.byn",
      "line": 369,
      "column": 23,
      "operator": "boundary",
      "original": "b >= 'A'",
      "mutated": "b > 'A'"
    },
    {
      "id": 479,
      "file": "<std>/json/reader.byn",
      "line": 369,
      "column": 23,
      "operator": "relational",
      "original": "b >= 'A'",
      "mutated": "b < 'A'"
    },
    {
      "id": 480,
      "file": "<std>/json/reader.byn",
      "line": 369,
      "column": 35,
      "operator": "boundary",
      "original": "b <= 'F'",
      "mutated": "b < 'F'"
    },
    {
      "id": 481,
      "file": "<std>/json/reader.byn",
      "line": 369,
      "column": 35,
      "operator": "relational",
      "original": "b <= 'F'",
      "mutated": "b > 'F'"
    },
    {
      "id": 482,
      "file": "<std>/json/reader.byn",
      "line": 370,
      "column": 17,
      "operator": "statement",
      "original": "d = u32(b - 'A') + 10",
      "mutated": ""
    },
    {
      "id": 483,
      "file": "<std>/json/reader.byn",
      "line": 370,
      "column": 21,
      "operator": "arithmetic",
      "original": "u32(b - 'A') + 10",
      "mutated": "u32(b - 'A') - 10"
    },
    {
      "id": 484,
      "file": "<std>/json/reader.byn",
      "line": 370,
      "column": 25,
      "operator": "arithmetic",
      "original": "b - 'A'",
      "mutated": "b + 'A'"
    },
    {
      "id": 485,
      "file": "<std>/json/reader.byn",
      "line": 370,
      "column": 36,
      "operator": "literal",
      "original": "10",
      "mutated": "11"
    },
    {
      "id": 486,
      "file": "<std>/json/reader.byn",
      "line": 370,
      "column": 36,
      "operator": "literal",
      "original": "10",
      "mutated": "9"
    },
    {
      "id": 487,
      "file": "<std>/json/reader.byn",
      "line": 374,
      "column": 13,
      "operator": "statement",
      "original": "value = value * 16 + d",
      "mutated": ""
    },
    {
      "id": 488,
      "file": "<std>/json/reader.byn",
      "line": 374,
      "column": 21,
      "operator": "arithmetic",
      "original": "value * 16 + d",
      "mutated": "value * 16 - d"
    },
    {
      "id": 489,
      "file": "<std>/json/reader.byn",
      "line": 374,
      "column": 21,
      "operator": "arithmetic",
      "original": "value * 16",
      "mutated": "value / 16"
    },
    {
      "id": 490,
      "file": "<std>/json/reader.byn",
      "line": 374,
      "column": 29,
      "operator": "literal",
      "original": "16",
      "mutated": "17"
    },
    {
      "id": 491,
      "file": "<std>/json/reader.byn",
      "line": 374,
      "column": 29,
      "operator": "literal",
      "original": "16",
      "mutated": "15"
    },
    {
      "id": 492,
      "file": "<std>/json/reader.byn",
      "line": 375,
      "column": 13,
      "operator": "statement",
      "original": "pos += 1",
      "mutated": ""
    },
    {
      "id": 493,
      "file": "<std>/json/reader.byn",
      "line": 375,
      "column": 13,
      "operator": "arithmetic",
      "original": "pos += 1",
      "mutated": "pos -= 1"
    },
    {
      "id": 494,
      "file": "<std>/json/reader.byn",
      "line": 375,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "2"
    },
    {
      "id": 495,
      "file": "<std>/json/reader.byn",
      "line": 375,
      "column": 20,
      "operator": "literal",
      "original": "1",
      "mutated": "0"
    },
    {
      "id": 496,
      "file": "<std>/json/reader.byn",
      "line": 377,
      "column": 16,
      "operator": "emptyReturn",
      "original": "value",
      "mutated": "0"
    },
    {
      "id": 497,
      "file": "<std>/json/value.byn",
      "line": 38,
      "column": 62,
      "operator": "literal",
      "original": "0",
      "mutated": "1"
    },
    {
      "id": 498,
      "file": "<std>/json/value.byn",
      "line": 38,
      "column": 62,
      "operator": "literal",
      "original": "0",
      "mutated": "-1"
    },
    {
      "id": 499,
      "file": "<std>/json/value.byn",
      "line": 39,
      "column": 16,
      "operator": "emptyReturn",
      "original": "$\"{sb.finish()}\"",
      "mutated": "\"\""
    },
    {
      "id": 500,
      "file": "std-json.byn",
      "line": 7,
      "column": 13,
      "operator": "statement",
      "original": "print($\"syntax: {e.message} at {e.line}:{e.column}\")",
      "mutated": ""
    },
    {
      "id": 501,
      "file": "std-json.byn",
      "line": 11,
      "column": 13,
      "operator": "statement",
      "original": "print($\"too deep at {e.offset}\")",
      "mutated": ""
    },
    {
      "id": 502,
      "file": "std-json.byn",
      "line": 19,
      "column": 16,
      "operator": "logical",
      "original": "m.key == \"name\" && m.value is .text(let name)",
      "mutated": "m.key == \"name\" || m.value is .text(let name)"
    },
    {
      "id": 503,
      "file": "std-json.byn",
      "line": 19,
      "column": 16,
      "operator": "relational",
      "original": "m.key == \"name\"",
      "mutated": "m.key != \"name\""
    },
    {
      "id": 504,
      "file": "std-json.byn",
      "line": 19,
      "column": 64,
      "operator": "statement",
      "original": "print($\"name: {name}\")",
      "mutated": ""
    },
    {
      "id": 505,
      "file": "std-json.byn",
      "line": 22,
      "column": 5,
      "operator": "statement",
      "original": "print(json.Json.encode(v) catch \"not encodable\")",
      "mutated": ""
    },
    {
      "id": 506,
      "file": "std-json.byn",
      "line": 23,
      "column": 5,
      "operator": "statement",
      "original": "print(json.Json.encode(v, indent: 2) catch \"not encodable\")",
      "mutated": ""
    },
    {
      "id": 507,
      "file": "std-json.byn",
      "line": 23,
      "column": 39,
      "operator": "literal",
      "original": "2",
      "mutated": "3"
    },
    {
      "id": 508,
      "file": "std-json.byn",
      "line": 23,
      "column": 39,
      "operator": "literal",
      "original": "2",
      "mutated": "1"
    },
    {
      "id": 509,
      "file": "std-json.byn",
      "line": 27,
      "column": 5,
      "operator": "statement",
      "original": "show(\"\"\"{\"name\": \"Bayān\", \"tags\": [\"a\", \"b\"], \"size\": 1.5, \"ok\": true, \"none\": null, \"empty\": {}}\"\"\")",
      "mutated": ""
    },
    {
      "id": 510,
      "file": "std-json.byn",
      "line": 28,
      "column": 5,
      "operator": "statement",
      "original": "show(\"[1, 2\")",
      "mutated": ""
    },
    {
      "id": 511,
      "file": "std-json.byn",
      "line": 29,
      "column": 5,
      "operator": "statement",
      "original": "show(\"[\".repeated(200))",
      "mutated": ""
    },
    {
      "id": 512,
      "file": "std-json.byn",
      "line": 29,
      "column": 23,
      "operator": "literal",
      "original": "200",
      "mutated": "201"
    },
    {
      "id": 513,
      "file": "std-json.byn",
      "line": 29,
      "column": 23,
      "operator": "literal",
      "original": "200",
      "mutated": "199"
    }
  ]
}
