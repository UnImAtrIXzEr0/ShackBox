//! XARA's HF (`hf`, was `tests/link.rs`) and FM (`fm`, was `tests/fm_link.rs`)
//! link tests in one binary, so the `sim` module they share is all used.
mod fm;
#[path = "../golden/mod.rs"]
mod golden;
mod hf;
mod sim;
