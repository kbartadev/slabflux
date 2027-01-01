# Foundation: Stateful Baremetal JSON Parser

**Header:** [`include/slabflux/transport/baremetal_json_parser.hpp`](../../../include/slabflux/transport/baremetal_json_parser.hpp)

## 1. Theoretical & Hardware Foundation
Parsing JSON off the wire with recursive descent or dynamically allocated Abstract Syntax Trees (ASTs) undermines deterministic latency: deep nesting risks stack overflow, and AST construction triggers heap allocations (`malloc`/`free`).

The `baremetal_json_parser` replaces dynamic ASTs with a **Resumable Deterministic Finite Automaton (DFA)** operating over a caller-supplied, contiguous `json_token` tape:
- **Threaded Code (Computed Gotos)**: Rather than a single large `switch(state)` statement—which compiles to a shared indirect branch that can suffer Branch Target Buffer (BTB) mispredictions—the DFA uses a static jump table (`static const void* const dispatch[]`) of label addresses (`&&L_ROOT_VALUE`, ..., `&&L_DONE`) and transitions directly via `goto *dispatch[(uint8_t)frame.state]`.
- **Contiguous Index-Based Token Tape**: Structural relationships in the JSON tree are encoded using integer indices (`int32_t parent`, `uint32_t start`, `uint32_t length`, `uint32_t size`) inside `json_frame::tokens` rather than heap pointers, keeping traversal cache-local and allocation-free.
- **SIMD-Accelerated String Scanning**: Inside `L_IN_STRING`, scanning for `"`, `\`, or unescaped control characters (`< 32`) is delegated to `json::find_string_delimiter` (from `json_simd_utils.hpp`), avoiding byte-by-byte scalar loops on long string payloads.
- **Resumable Streaming**: If the input `std::string_view` ends mid-token, the parser records `frame.total_bytes_consumed` and returns `json_status::INCOMPLETE`, resuming from the saved `frame.state` on the next call (or resetting via `frame.reset()` if `frame.total_bytes_consumed > buffer.size()`).

## 2. Grounding in Codebase
- [`include/slabflux/transport/baremetal_json_parser.hpp`](../../../include/slabflux/transport/baremetal_json_parser.hpp):
  - `struct json_token`: Defines `enum class type : uint8_t { OBJECT, ARRAY, STRING, NUMBER, BOOL_TRUE, BOOL_FALSE, NULL_VAL, KEY }` along with `start`, `length`, `size`, and `parent`.
  - `enum class json_parser_state : uint8_t`: 15 DFA states (`ROOT_VALUE` through `DONE`).
  - `enum class json_status`: `{ OK, INCOMPLETE, ERROR }`.
  - `struct json_frame`: Holds `json_token* tokens`, `max_tokens`, `token_count`, `state`, `ret_state`, `total_bytes_consumed`, `token_start`, `current_parent`, `literal_idx`, `escape_pending`, and `reset()`.
  - `class baremetal_json_parser`: Implements `static json_status parse(std::string_view buffer, json_frame& frame, bool is_eof = false) noexcept` and `skip_whitespace`.

## 3. References
1. **Ertl, M. A., & Gregg, D.** (2003). *Optimizing indirect branch prediction accuracy in virtual machine interpreters*. ACM SIGPLAN. (Computed-goto threaded dispatch and BTB prediction behavior).
2. **Langdale, G., & Lemire, D.** (2019). *Parsing Gigabytes of JSON per Second*. VLDB Journal. (Tape-based JSON representation and SIMD string scanning).
