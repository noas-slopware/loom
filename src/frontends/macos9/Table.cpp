#include "Table.h"

#include "Page.h"
#include "Text.h"

#include <algorithm>
#include <map>
#include <numeric>

namespace loom::macos9 {

namespace {

const UInt16 kRow = 18, kHeader = 17;
const int kPitch = kRow + 1;   // with the line between two rows
const DataBrowserPropertyID kFirst = 'col\0';   // and one more for each column

Table *of(ControlRef c) { return static_cast<Table *>(reinterpret_cast<ControlView *>(GetControlReference(c))); }

} // namespace

Table::Table(Window &w, std::vector<Column> columns) : ControlView(w), m_columns(std::move(columns)), m_made(m_columns)
{
    const Rect r = box(0, 0, 200, 100);
    ControlRef c;
    CreateDataBrowserControl(w.ref(), &r, kDataBrowserListView, &c);
    made(c);
    const Boolean plain = false;
    SetControlData(c, kControlNoPart, kControlDataBrowserIncludesFrameAndFocusTag, sizeof plain, &plain);
    DataBrowserCallbacks cb{};
    cb.version = kDataBrowserLatestCallbacks;
    InitDataBrowserCallbacks(&cb);
    static const auto dataUPP = NewDataBrowserItemDataUPP(data);
    static const auto notifyUPP = NewDataBrowserItemNotificationUPP(notify);
    static const auto cellUPP = NewDataBrowserDrawItemUPP(cell);
    cb.u.v1.itemDataCallback = dataUPP;
    // No itemCompareCallback: the backend sorts, and with one 7000 rows take half a second longer, twice. See rowOf.
    cb.u.v1.itemNotificationCallback = notifyUPP;
    static const auto addUPP = NewDataBrowserAddDragItemUPP(addToDrag);
    static const auto acceptUPP = NewDataBrowserAcceptDragUPP(accept);
    static const auto receiveUPP = NewDataBrowserReceiveDragUPP(receive);
    static const auto draggedUPP = NewDataBrowserPostProcessDragUPP(dragged);
    cb.u.v1.addDragItemCallback = addUPP;
    cb.u.v1.acceptDragCallback = acceptUPP;
    cb.u.v1.receiveDragCallback = receiveUPP;
    cb.u.v1.postProcessDragCallback = draggedUPP;
    SetControlDragTrackingEnabled(c, true);
    SetDataBrowserCallbacks(c, &cb);
    DataBrowserCustomCallbacks cc{};
    cc.version = kDataBrowserLatestCustomCallbacks;
    InitDataBrowserCustomCallbacks(&cc);
    cc.u.v1.drawItemCallback = cellUPP;
    static const auto hitUPP = NewDataBrowserHitTestUPP(hit);
    static const auto trackUPP = NewDataBrowserTrackingUPP(track);
    // Without these two a click on a cell that is drawn here counts as one beside every row.
    cc.u.v1.hitTestCallback = hitUPP;
    cc.u.v1.trackingCallback = trackUPP;
    SetDataBrowserCustomCallbacks(c, &cc);
    for (size_t i = 0; i < m_columns.size(); ++i)
        if (m_columns[i].shown)
            addColumn(i, kDataBrowserListViewAppendColumn);
    SetDataBrowserTableViewRowHeight(c, kRow);
    SetDataBrowserListViewHeaderBtnHeight(c, kHeader);
    SetDataBrowserHasScrollBars(c, false, true);
    SetDataBrowserSelectionFlags(c, kDataBrowserDragSelect | kDataBrowserCmdTogglesSelection);
    rows.replacing.connect(m_life, [this] {
        if (!selected())
            return;
        m_kept.clear();
        const std::vector<std::string> which = whichRows();
        for (const int i : selection())
            if (i >= 0 && i < int(which.size()))
                m_kept.insert(which[size_t(i)]);
    });
    rows.reset.connect(m_life, [this] {
        m_pictures.clear();
        refill();
    });
    Images::get().arrived.connect(m_life, [this](const ImageKey &key) {
        if (std::erase(m_pictures, key))
            redraw();
    });
    rows.changed.connect(m_life, [this](int, int) {
        if (rows.count() != m_count)
            refill();
        else
            later();
    });
}

// The Data Browser still reports that the selection goes, so its control goes first.
Table::~Table()
{
    m_quiet = true;
    Images::get().forget(this);
    dispose();
}

void Table::addColumn(size_t i, UInt32 at)
{
    const Str title(m_columns[i].title);
    DataBrowserListViewColumnDesc d{};
    d.propertyDesc.propertyID = kFirst + i;
    d.propertyDesc.propertyType = kDataBrowserCustomType;
    d.propertyDesc.propertyFlags = kDataBrowserListViewSelectionColumn | kDataBrowserListViewMovableColumn | (m_columns[i].sort.empty() ? 0 : kDataBrowserListViewSortableColumn);
    d.headerBtnDesc.version = kDataBrowserListViewLatestHeaderDesc;
    d.headerBtnDesc.minimumWidth = 24;
    d.headerBtnDesc.maximumWidth = 900;
    d.headerBtnDesc.titleString = title;
    d.headerBtnDesc.initialOrder = kDataBrowserOrderIncreasing;
    d.headerBtnDesc.btnFontStyle.flags = kControlUseFontMask | kControlUseJustMask;
    d.headerBtnDesc.btnFontStyle.font = kControlFontViewSystemFont;
    d.headerBtnDesc.btnFontStyle.just = m_columns[i].just;
    d.headerBtnDesc.btnContentInfo.contentType = kControlContentTextOnly;
    AddDataBrowserListViewColumn(m_ref, &d, at);
    SetDataBrowserTableViewNamedColumnWidth(m_ref, kFirst + i, UInt16(m_columns[i].width));
}

void Table::showColumn(size_t i, bool on)
{
    if (m_columns[i].shown == on)
        return;
    m_columns[i].shown = on;
    if (on)
        addColumn(i, UInt32(std::count_if(m_columns.begin(), m_columns.begin() + long(i), [](const Column &c) { return c.shown; })));
    else
        RemoveDataBrowserTableViewColumn(m_ref, kFirst + i);
    placed();
    redraw();
}

std::string Table::layoutText() const
{
    std::vector<std::pair<UInt32, std::string>> shown;
    std::string out;
    for (size_t i = 0; i < m_columns.size(); ++i) {
        UInt32 at = 0;
        UInt16 width = UInt16(m_columns[i].width);
        if (m_columns[i].shown) {
            GetDataBrowserTableViewColumnPosition(m_ref, kFirst + i, &at);
            GetDataBrowserTableViewNamedColumnWidth(m_ref, kFirst + i, &width);
            shown.emplace_back(at, m_columns[i].title + "|" + std::to_string(width) + "|1;");
        } else {
            out += m_columns[i].title + "|" + std::to_string(width) + "|0;";
        }
    }
    std::sort(shown.begin(), shown.end());
    std::string first;
    for (const auto &[at, text] : shown)
        first += text;
    return first + out;
}

void Table::setLayout(const std::string &text)
{
    std::vector<Column> now, rest = m_made;
    for (size_t from = 0; from < text.size();) {
        const size_t end = std::min(text.find(';', from), text.size());
        const std::string one = text.substr(from, end - from);
        from = end + 1;
        const size_t a = one.find('|'), b = one.rfind('|');
        if (a == std::string::npos || a == b)
            continue;
        const auto c = std::find_if(rest.begin(), rest.end(), [&](const Column &x) { return x.title == one.substr(0, a); });
        if (c == rest.end())
            continue;
        // A narrow column stays one that keeps its width when the window grows.
        const int width = std::atoi(one.c_str() + a + 1);
        if (c->width > 64 || width <= 64)
            c->width = std::clamp(width, 24, 900);
        c->shown = one.substr(b + 1) == "1";
        now.push_back(std::move(*c));
        rest.erase(c);
    }
    now.insert(now.end(), std::make_move_iterator(rest.begin()), std::make_move_iterator(rest.end()));
    for (size_t i = 0; i < m_columns.size(); ++i)
        if (m_columns[i].shown)
            RemoveDataBrowserTableViewColumn(m_ref, kFirst + i);
    m_columns = std::move(now);
    for (size_t i = 0; i < m_columns.size(); ++i)
        if (m_columns[i].shown)
            addColumn(i, kDataBrowserListViewAppendColumn);
    placed();
    if (!m_sort.empty())
        showSort(m_sort, m_ascending);
    redraw();
}

std::vector<std::string> Table::whichRows() const
{
    std::vector<std::string> out;
    std::map<std::string, int> seen;
    for (int i = 0; i < rows.count(); ++i) {
        const Json r = rows.row(i);
        std::string what;
        for (const char *key : {"oid", "key", "id", "track", "mediaNumber", "title", "name"})
            if (const Json &v = base::jget(r, key); v.is_string() || v.is_number()) {
                what = v.is_string() ? v.get<std::string>() : v.dump();
                if (!what.empty())
                    break;
            }
        const int n = seen[what]++;
        out.push_back(n ? what + "\n" + std::to_string(n) : what);
    }
    return out;
}

void Table::refill()
{
    // Items are places, so only the number of them changes.
    m_quiet = true;
    clearSelection();
    // The same rows in another order come at once. They stay, blank, until it is known that there are none.
    if (m_count && !rows.count() && !m_none) {
        m_quiet = false;
        later();
        base::Loop::instance().invokeLater([this] {
            if (rows.count() || rows.loading())
                return;
            m_none = true;
            refill();
            m_none = false;
        }, m_life.guard());
        return;
    }
    int was = std::exchange(m_count, rows.count());
    // One by one takes five times as long as all of them.
    if ((was - m_count) * 5 > was) {
        RemoveDataBrowserItems(m_ref, kDataBrowserNoItem, 0, nullptr, kDataBrowserItemNoProperty);
        SetDataBrowserScrollPosition(m_ref, 0, 0);
        was = 0;
    }
    std::vector<DataBrowserItemID> ids;
    for (int i = std::min(was, m_count); i < std::max(was, m_count); ++i)
        ids.push_back(DataBrowserItemID(i + 1));
    if (m_count > was)
        AddDataBrowserItems(m_ref, kDataBrowserNoItem, UInt32(ids.size()), ids.data(), kDataBrowserItemNoProperty);
    else if (m_count < was)
        RemoveDataBrowserItems(m_ref, kDataBrowserNoItem, UInt32(ids.size()), ids.data(), kDataBrowserItemNoProperty);
    // What was selected in a list stays so when it comes again.
    if (const std::set<std::string> kept = std::exchange(m_kept, {}); !kept.empty()) {
        std::vector<int> again;
        const std::vector<std::string> which = whichRows();
        for (size_t i = 0; i < which.size(); ++i)
            if (kept.contains(which[i]))
                again.push_back(int(i));
        if (!again.empty())
            selectAll(again);
    }
    m_quiet = false;
    m_selected = -1;
    later();
    if (selectionChanged)
        selectionChanged();
}

// Everything that came in this turn of the loop is drawn once.
void Table::later()
{
    if (std::exchange(m_pending, true))
        return;
    base::Loop::instance().invokeLater([this] {
        m_pending = false;
        draw();
    }, m_life.guard());
}

int Table::room() const { return std::max(kPitch, heightOf(frame) - kHeader - 2); }

void Table::placed()
{
    ControlView::placed();
    if (!shown() || EmptyRect(&frame))
        return;
    // A list that got taller doesn't stay past its end.
    UInt32 top = 0, across = 0;
    GetDataBrowserScrollPosition(m_ref, &top, &across);
    if (const int most = std::max(0, m_count * kPitch - room()); int(top) > most)
        SetDataBrowserScrollPosition(m_ref, UInt32(most), across);
    // Narrow columns (times, counts) keep their width, the others share the rest as they did before.
    const int wide = widthOf(frame) - metric(kThemeMetricScrollBarWidth) - 4;
    int all = 0, fixed = 0;
    std::vector<UInt16> widths(m_columns.size());
    for (size_t i = 0; i < widths.size(); ++i) {
        if (!m_columns[i].shown)
            continue;
        GetDataBrowserTableViewNamedColumnWidth(m_ref, kFirst + i, &widths[i]);
        (m_columns[i].width <= 64 ? fixed : all) += widths[i];
    }
    if (all <= 0 || wide <= fixed || all + fixed == wide)
        return;
    const int share = wide - fixed;
    int left = share;
    size_t last = 0;
    for (size_t i = 0; i < widths.size(); ++i)
        if (m_columns[i].shown && m_columns[i].width > 64)
            last = i;
    for (size_t i = 0; i < widths.size(); ++i) {
        if (!m_columns[i].shown || m_columns[i].width <= 64)
            continue;
        const int n = i == last ? left : std::max(24, widths[i] * share / all);
        SetDataBrowserTableViewNamedColumnWidth(m_ref, kFirst + i, UInt16(std::max(24, n)));
        left -= n;
    }
}

pascal OSStatus Table::data(ControlRef, DataBrowserItemID, DataBrowserPropertyID, DataBrowserItemDataRef, Boolean) { return errDataBrowserPropertyNotSupported; }

pascal void Table::notify(ControlRef c, DataBrowserItemID item, DataBrowserItemNotification what)
{
    Table *self = of(c);
    if (what == kDataBrowserSelectionSetChanged || what == kDataBrowserItemSelected || what == kDataBrowserItemDeselected || what == kDataBrowserItemRemoved)
        self->m_selected = -1;
    if (self->m_quiet)
        return;
    base::Loop &loop = base::Loop::instance();
    switch (what) {
    case kDataBrowserItemDoubleClicked:
        // Not in here: it may take this very table away.
        loop.invokeLater([self, row = self->rowOf(item), apart = (GetCurrentKeyModifiers() & cmdKey) != 0] {
            if (self->open)
                self->open(row, apart);
        }, self->m_life.guard());
        break;
    case kDataBrowserSelectionSetChanged:
        loop.invokeLater([self] {
            if (self->selectionChanged)
                self->selectionChanged();
        }, self->m_life.guard());
        break;
    case kDataBrowserUserStateChanged: {
        DataBrowserPropertyID id = 0;
        DataBrowserSortOrder order = kDataBrowserOrderIncreasing;
        GetDataBrowserSortProperty(c, &id);
        GetDataBrowserSortOrder(c, &order);
        if (id < kFirst || id >= kFirst + self->m_columns.size())
            break;
        const std::string key = self->m_columns[id - kFirst].sort;
        const bool up = order != kDataBrowserOrderDecreasing;
        if (key.empty() || (key == self->m_sort && up == self->m_ascending))
            break;   // a column was moved or made wider
        self->m_sort = key;
        self->m_ascending = up;
        loop.invokeLater([self, key] {
            if (self->sort)
                self->sort(key);
        }, self->m_life.guard());
        break;
    }
    default:
        break;
    }
}

pascal Boolean Table::addToDrag(ControlRef c, DragReference drag, DataBrowserItemID item, ItemReference *ref)
{
    Table *self = of(c);
    Dragged &now = macos9::dragged();
    if (now.from != self) {   // the first of them
        now = self->drags ? self->drags() : Dragged();
        now.from = self;
    }
    if (now.what.kind.empty())
        return false;
    *ref = item;
    addFlavor(drag, item);
    return true;
}
pascal Boolean Table::accept(ControlRef c, DragReference, DataBrowserItemID)
{
    const Dragged &now = macos9::dragged();
    return !now.what.kind.empty() && of(c)->takes && of(c)->takes(now);
}
pascal Boolean Table::receive(ControlRef c, DragReference, DataBrowserItemID item)
{
    Table *self = of(c);
    if (!accept(c, nullptr, item))
        return false;
    base::Loop::instance().invokeLater([self, what = macos9::dragged(), row = self->rowOf(item)] {
        if (self->take)
            self->take(what, row);
    }, self->m_life.guard());
    return true;
}
pascal void Table::dragged(ControlRef, DragReference, OSStatus) { macos9::dragged() = {}; }

pascal void Table::cell(ControlRef c, DataBrowserItemID item, DataBrowserPropertyID property, DataBrowserItemState state, const Rect *r, SInt16, Boolean)
{
    Table *self = of(c);
    const size_t column = property - kFirst;
    const int i = self->rowOf(item);
    if (column >= self->m_columns.size())
        return;
    RGBColor back, fore;
    GetBackColor(&back);
    GetForeColor(&fore);
    if (state & kDataBrowserItemIsSelected) {
        RGBColor hilite;
        LMGetHiliteRGB(&hilite);
        RGBBackColor(&hilite);
        EraseRect(r);
    }
    const Json row = self->rows.row(i);
    if (row.empty()) {
        // Asked for in one go once this pass of drawing is over.
        if (self->m_to < self->m_from) {
            self->m_from = self->m_to = i;
            base::Loop::instance().invokeLater([self] {
                const int from = self->m_from, n = self->m_to - from + 1;
                self->m_to = self->m_from - 1;
                self->rows.want(from, n);
            }, self->m_life.guard());
        }
        self->m_from = std::min(self->m_from, i);
        self->m_to = std::max(self->m_to, i);
    } else {
        const Column &col = self->m_columns[column];
        if (self->dimmed && self->dimmed(row)) {
            const RGBColor grey = {0x7777, 0x7777, 0x7777};
            RGBForeColor(&grey);
        } else {
            ForeColor(blackColor);
        }
        CGrafPtr port;
        GetPort(&port);
        const bool strong = self->bold && self->bold(row);
        const Style face = GetPortTextFace(port);
        Rect at = inset(*r, 2, 0);
        if (col.picture || col.icon) {
            const int top = at.top + (heightOf(at) - 16) / 2;
            const ImageKey want{col.picture ? col.picture(row) : std::string(), 16};
            if (want.first.empty() || !Images::get().draw(want, box(at.left, top, 16, 16))) {
                if (col.icon)
                    drawIcon(col.icon(row), at.left, top);
                if (!want.first.empty() && std::find(self->m_pictures.begin(), self->m_pictures.end(), want) == self->m_pictures.end()) {
                    if (self->m_pictures.size() == 60)   // more than fit on a screen
                        self->m_pictures.erase(self->m_pictures.begin());
                    self->m_pictures.push_back(want);
                    base::Loop::instance().invokeLater([self] { Images::get().want(self, self->m_pictures); }, self->m_life.guard());
                }
            }
            at.left += 20;
        }
        drawText(col.place ? std::to_string(self->rows.place(i) + 1) : col.text(row), at, strong ? kThemeSmallEmphasizedSystemFont : kThemeViewsFont, col.just);
        TextFace(face);
    }
    RGBBackColor(&back);
    RGBForeColor(&fore);
}

void Table::over()
{
    if (m_count || (empty.empty() && !rows.loading()))
        return;
    ForeColor(blackColor);
    drawMessage(rows.message(empty), rect(frame.left + 8, frame.top + kHeader + 40, frame.right - 20, frame.top + kHeader + 56));
}

// Items are numbered from the top. For a descending column the browser turns the list round, and the backend has sorted
// the rows that way already, so there the last item is the first row.
bool Table::turned() const
{
    DataBrowserSortOrder order = kDataBrowserOrderIncreasing;
    GetDataBrowserSortOrder(m_ref, &order);
    return order == kDataBrowserOrderDecreasing;
}
int Table::rowOf(DataBrowserItemID item) const { return item == kDataBrowserNoItem ? -1 : turned() ? m_count - int(item) : int(item) - 1; }
DataBrowserItemID Table::itemOf(int row) const { return DataBrowserItemID(turned() ? m_count - row : row + 1); }

std::vector<int> Table::selection() const
{
    std::vector<int> out;
    const Handle h = NewHandle(0);
    if (GetDataBrowserItems(m_ref, kDataBrowserNoItem, false, kDataBrowserItemIsSelected, h) == noErr) {
        const auto *ids = reinterpret_cast<const DataBrowserItemID *>(*h);
        const bool down = turned();   // asked once: it is a call for every row otherwise
        const Size n = GetHandleSize(h) / Size(sizeof *ids);
        out.reserve(size_t(n));
        for (Size i = 0; i < n; ++i)
            out.push_back(down ? m_count - int(ids[i]) : int(ids[i]) - 1);
    }
    DisposeHandle(h);
    std::sort(out.begin(), out.end());
    return out;
}

int Table::selected() const
{
    if (m_selected < 0) {   // the menus ask several times for every key, and the browser goes through all rows
        UInt32 n = 0;
        m_selected = GetDataBrowserItemCount(m_ref, kDataBrowserNoItem, false, kDataBrowserItemIsSelected, &n) == noErr ? int(n) : 0;
    }
    return m_selected;
}

void Table::selectAll(const std::vector<int> &rows)
{
    std::vector<DataBrowserItemID> ids;
    for (const int i : rows)
        ids.push_back(itemOf(i));
    if (ids.empty())
        clearSelection();
    else
        SetDataBrowserSelectedItems(m_ref, UInt32(ids.size()), ids.data(), kDataBrowserItemsAssign);
}
void Table::select(int i)
{
    const DataBrowserItemID id = itemOf(i);
    if (i >= 0 && i < m_count && SetDataBrowserSelectedItems(m_ref, 1, &id, kDataBrowserItemsAssign) == noErr)
        reveal(i);
}

// No items stand for all of them, but only when removing: assigning none changes nothing.
void Table::clearSelection()
{
    SetDataBrowserSelectedItems(m_ref, 0, nullptr, kDataBrowserItemsRemove);
    m_selected = -1;
}

// Not RevealDataBrowserItem: that one stops short of the row in a long list.
void Table::reveal(int i, int above)
{
    if (i < 0 || i >= m_count)
        return;
    UInt32 top = 0, left = 0;
    GetDataBrowserScrollPosition(m_ref, &top, &left);
    const int room = this->room(), y = i * kPitch;
    int to = int(top);
    if (above >= 0)
        to = y - above * kPitch;
    else if (y < to)
        to = y;
    else if (y + kPitch > to + room)
        to = y + kPitch - room;
    to = std::max(0, std::min(to, m_count * kPitch - room));
    if (to != int(top))
        SetDataBrowserScrollPosition(m_ref, UInt32(to), left);
}

void Table::about(const std::string &what)
{
    if (std::exchange(m_about, what) != what)
        SetDataBrowserScrollPosition(m_ref, 0, 0);
}

void Table::showSort(const std::string &key, bool ascending)
{
    m_sort = key;
    m_ascending = ascending;
    m_quiet = true;
    for (size_t i = 0; i < m_columns.size(); ++i)
        if (!key.empty() && m_columns[i].sort == key) {
            SetDataBrowserSortProperty(m_ref, kFirst + i);
            SetDataBrowserSortOrder(m_ref, ascending ? kDataBrowserOrderIncreasing : kDataBrowserOrderDecreasing);
        }
    m_quiet = false;
}

int Table::rowAt(Point p) const
{
    UInt32 top = 0, left = 0;
    GetDataBrowserScrollPosition(m_ref, &top, &left);
    const int y = p.v - frame.top - kHeader - 1;
    const int i = (y + int(top)) / kPitch;
    return y >= 0 && i < m_count ? i : -1;
}

bool Table::click(const EventRecord &e, Point p)
{
    const bool title = columnsMoved && p.v < frame.top + kHeader + 4;
    const std::string was = title ? layoutText() : std::string();
    const base::Guard here = m_life.guard();   // sorting may lead to another page
    // A plain click on one of several chosen rows leaves only that one, as in the Finder. The Data Browser keeps them for a drag.
    const int i = e.modifiers & (shiftKey | cmdKey | controlKey) ? -1 : rowAt(p);
    const bool oneOf = i >= 0 && p.h < frame.right - 16 && selected() > 1 && IsDataBrowserItemSelected(m_ref, itemOf(i));
    HandleControlClick(m_ref, p, e.modifiers, reinterpret_cast<ControlActionUPP>(-1));
    if (!here)
        return true;
    if (title && layoutText() != was)
        columnsMoved();
    if (Point up; oneOf && here) {
        GetMouse(&up);
        if (std::abs(up.h - p.h) < 4 && std::abs(up.v - p.v) < 4) {
            const DataBrowserItemID id = itemOf(i);
            SetDataBrowserSelectedItems(m_ref, 1, &id, kDataBrowserItemsAssign);
        }
    }
    return true;
}

void Table::contextual(const EventRecord &e, Point p)
{
    const int i = rowAt(p);
    if (i >= 0 && !IsDataBrowserItemSelected(m_ref, itemOf(i)))
        select(i);
    if (menu)
        menu(e.where);
}

void Table::focused(bool on) { SetKeyboardFocus(window.ref(), m_ref, on ? kControlFocusNextPart : kControlFocusNoPart); }

bool Table::key(const EventRecord &e, char c)
{
    switch (c) {
    case kReturnCharCode:
    case kEnterCharCode:
        if (const auto s = selection(); !s.empty() && open) {
            open(s.front(), e.modifiers & cmdKey);
            return true;
        }
        return false;   // the default button's
    case kUpArrowCharCode:
    case kDownArrowCharCode:
    case kPageUpCharCode:
    case kPageDownCharCode:
    case kHomeCharCode:
    case kEndCharCode:
        HandleControlKey(m_ref, SInt16((e.message & keyCodeMask) >> 8), c, e.modifiers);
        return true;
    default:
        break;
    }
    if (static_cast<unsigned char>(c) <= ' ' || c == kDeleteCharCode || !jump || e.modifiers & (cmdKey | controlKey))
        return false;
    if (e.when - m_typedTick > UInt32(2 * LMGetKeyThresh()))
        m_typed.clear();
    m_typedTick = e.when;
    m_typed += c;
    jump(m_typed);
    return true;
}

bool Table::can(Command c) const
{
    switch (c) {
    case Command::SelectAll: return m_count > 0;
    case Command::SelectNone: return selected() > 0;
    case Command::Open:
    case Command::OpenNew: return open && selected() > 0;
    default: return false;
    }
}

void Table::run(Command c)
{
    if (c == Command::SelectAll) {
        // Not kDataBrowserEditMsgSelectAll: that takes 4.6 seconds for 6750 rows on a G3, this 0.08.
        std::vector<DataBrowserItemID> ids(size_t(m_count), 0);
        std::iota(ids.begin(), ids.end(), DataBrowserItemID(1));
        SetDataBrowserSelectedItems(m_ref, UInt32(ids.size()), ids.data(), kDataBrowserItemsAssign);
    } else if (c == Command::SelectNone)
        clearSelection();
    else if (const auto s = selection(); !s.empty() && open)
        open(s.front(), c == Command::OpenNew);
}

} // namespace loom::macos9
