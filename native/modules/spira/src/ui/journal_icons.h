#pragma once

#include "canvas.h"

namespace spira::ui {
// -1 is the book used by the Journal button. Groups 0-7 follow tracker order.
void journal_icon(Canvas&,int x,int y,int radius,bool sequel,int group,Color tint);
}
