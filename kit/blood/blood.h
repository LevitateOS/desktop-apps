// The BLOODLOSS look: whether it is on, its colours, letters and words. The
// widgets pages are made of are in blocks.h. See "The BLOODLOSS look" in
// ../README.md for how a page uses it.
#pragma once

#include <QColor>
#include <QFont>
#include <QPixmap>
#include <QString>

// True when the program wears the BLOODLOSS look. Without the option
// LEVITATE_BLOODLOSS it is false at compile time: what stands behind
// `if (bloodLook())` is checked by the compiler and then left out, so its
// sources need not be there.
#ifdef LEVITATE_BLOODLOSS
inline constexpr bool bloodBuilt = true;
bool bloodLook();
#else
inline constexpr bool bloodBuilt = false;
consteval bool bloodLook() { return false; }
#endif

namespace blood {

// Whether `look` (the word after --look; empty: none was given) asks for this
// look: "blood", or no word on a system whose /etc/os-release has ID=bloodloss.
bool wanted(const QString &look);
// Puts it on: letters, palette, style. Once, before the first widget is made.
void apply();

// ---- Colours
inline constexpr QColor black(0x0a, 0x09, 0x09);  // every surface, and text on bone and red
inline constexpr QColor raised(0x1b, 0x16, 0x15); // under the pointer, the row in use
inline constexpr QColor line(0x3b, 0x35, 0x33);   // lines inside a window
inline constexpr QColor grey(0x99, 0x93, 0x8e);   // second text, borders of what one presses
inline constexpr QColor soft(0xc9, 0xc4, 0xbf);   // reading text
inline constexpr QColor bone(0xf1, 0xee, 0xea);   // names, what is chosen
inline constexpr QColor red(0xdc, 0x24, 0x40);    // the pulse
inline constexpr QColor fill(0xe8, 0x2f, 0x4a);   // the one main button
inline constexpr QColor wrong(0xff, 0x4a, 0x60);  // words of a real error

// ---- Letters. Sizes are the drawings' pixels.
QFont mono(qreal px, bool medium = false); // what one presses, names, values
QFont read(qreal px);                      // sentences
QFont tall(qreal px);                      // the one headline (Headline draws it)

// Words as this look writes what one presses and names: without capitals, but for
// single letters, names written their own way and file names ("Copy A to B" is
// "copy A to B"; "GIMP", "LevitateOS" and "/etc/X11" stay). For drawing only: a
// widget's text() keeps the app's words, which screen readers and the checks read.
QString small(const QString &words);
bool isMono(const QFont &font); // one of mono()'s: its words are drawn through small()

// ---- Pictures, sharp at every scale
// A small one-line icon by name: search check web sliders chat folder hearts
// lock trash jar doc down brush x bt home key copy re plus user pic term bell.
QPixmap icon(const QString &name, int px, const QColor &colour, qreal ratio);
// Pixel art from art/ (without ".png") in a box of `px`: scaled by the largest
// whole number of device pixels that fits, never smoothed. Empty when there is none.
QPixmap dots(const QString &name, int px, qreal ratio);
// The art for a program: by its name, else by its category; empty when there is none.
QString programArt(const QString &name, const QString &category = QString());

// Nothing moves: animations are turned off for the desktop, or this is a picture run.
bool still();

} // namespace blood
