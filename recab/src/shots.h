#pragma once

#include <QString>

class Window;

// Walks the states of A and B against the stand-in (fixtures/recab), saves a
// picture of each into `folder` (the names start with `look`), checks what the
// window says and that no text is cut off, and returns 0 when all was as expected.
int takeShots(Window &window, const QString &folder, const QString &look);
