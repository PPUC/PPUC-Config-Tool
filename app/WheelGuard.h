#pragma once

namespace ppucconfig::app {

// The mouse wheel scrolls the page, not the field under the pointer: a number
// box, a list or a slider changes its value by the wheel only once it has the
// focus, given by a click or by Tab. Without this, scrolling down a long form
// changes whatever field happens to pass under the pointer.
//
// Application-wide; installing it again does nothing.
void installWheelGuard();

} // namespace ppucconfig::app
