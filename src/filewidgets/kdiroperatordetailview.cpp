/*
    SPDX-FileCopyrightText: 2007 Peter Penz <peter.penz@gmx.at>

    SPDX-License-Identifier: LGPL-2.0-only
*/

#include "kdiroperatordetailview_p.h"
#include "kfileitemselectionemblem.h"

#include <algorithm>
#include <limits>

#include <kdirlister.h>
#include <kdirmodel.h>

#include <QApplication>
#include <QDragEnterEvent>
#include <QEvent>
#include <QHeaderView>
#include <QListView>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>

KDirOperatorDetailView::KDirOperatorDetailView(KDirOperator *dirOperator, QWidget *parent)
    : QTreeView(parent)
    , m_hideDetailColumns(false)
    , m_isEmblemClicked(false)
    , m_dirOperator(dirOperator)
{
    setRootIsDecorated(false);
    setSortingEnabled(true);
    setUniformRowHeights(true);
    setDragDropMode(QListView::DragOnly);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setVerticalScrollMode(QListView::ScrollPerPixel);
    setHorizontalScrollMode(QListView::ScrollPerPixel);

    const QFontMetrics metrics(viewport()->font());
    const int singleStep = metrics.height() * QApplication::wheelScrollLines();

    verticalScrollBar()->setSingleStep(singleStep);
    horizontalScrollBar()->setSingleStep(singleStep);
}

KDirOperatorDetailView::~KDirOperatorDetailView()
{
}

bool KDirOperatorDetailView::setViewMode(KFile::FileView viewMode)
{
    bool tree = false;

    if (KFile::isDetailView(viewMode)) {
        m_hideDetailColumns = false;
        setAlternatingRowColors(true);
    } else if (KFile::isTreeView(viewMode)) {
        m_hideDetailColumns = true;
        setAlternatingRowColors(false);
        tree = true;
    } else if (KFile::isDetailTreeView(viewMode)) {
        m_hideDetailColumns = false;
        setAlternatingRowColors(true);
        tree = true;
    } else {
        return false;
    }

    // Also in the flat view, where no expanders are drawn, to keep the leading padding
    setRootIsDecorated(true);
    setItemsExpandable(tree);
    // This allows to have a horizontal scrollbar in case this view is used as
    // a plain treeview instead of cutting off filenames, especially useful when
    // using KDirOperator in horizontally limited parts of an app.
    if (tree && m_hideDetailColumns) {
        header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    } else {
        header()->setSectionResizeMode(QHeaderView::Interactive);
    }

    return true;
}

void KDirOperatorDetailView::initViewItemOption(QStyleOptionViewItem *option) const
{
    QTreeView::initViewItemOption(option);
    option->textElideMode = Qt::ElideMiddle;
}

bool KDirOperatorDetailView::event(QEvent *event)
{
    if (event->type() == QEvent::Polish) {
        QHeaderView *headerView = header();
        headerView->setSectionResizeMode(0, QHeaderView::Stretch);
        headerView->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        headerView->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        headerView->setStretchLastSection(false);
        headerView->setSectionsMovable(false);

        setColumnHidden(KDirModel::Size, m_hideDetailColumns);
        setColumnHidden(KDirModel::ModifiedTime, m_hideDetailColumns);
        hideColumn(KDirModel::Type);
        hideColumn(KDirModel::Permissions);
        hideColumn(KDirModel::Owner);
        hideColumn(KDirModel::Group);
    } else if (event->type() == QEvent::UpdateRequest) {
        // A wheel movement will scroll 4 items
        if (model()->rowCount()) {
            verticalScrollBar()->setSingleStep((sizeHintForRow(0) / 3) * 4);
        }
    }

    return QTreeView::event(event);
}

void KDirOperatorDetailView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void KDirOperatorDetailView::mousePressEvent(QMouseEvent *event)
{
    if (isInSidePadding(event->pos())) {
        if (event->button() == Qt::LeftButton && isOnExpander(event->pos())) {
            QTreeView::mousePressEvent(event);
            return;
        }
        // Background, like the empty area below the items. Skip QTreeView, so that
        // another button doesn't toggle a top-level expander
        QAbstractItemView::mousePressEvent(event);
        const Qt::KeyboardModifiers modifiers = QApplication::keyboardModifiers();
        if (!(modifiers & Qt::ShiftModifier) && !(modifiers & Qt::ControlModifier)) {
            clearSelection();
        }
        return;
    }

    const QModelIndex index = indexAt(event->pos());
    // When selection emblem is clicked, select it and don't do anything else
    m_isEmblemClicked = KFileItemSelectionEmblem(this, index, m_dirOperator).handleMousePressEvent(event->pos());
    if (m_isEmblemClicked) {
        return;
    }

    QTreeView::mousePressEvent(event);

    if (!index.isValid()) {
        const Qt::KeyboardModifiers modifiers = QApplication::keyboardModifiers();
        if (!(modifiers & Qt::ShiftModifier) && !(modifiers & Qt::ControlModifier)) {
            clearSelection();
        }
    }
}

void KDirOperatorDetailView::mouseMoveEvent(QMouseEvent *event)
{
    // Disallow selection dragging when emblem is clicked
    if (m_isEmblemClicked) {
        return;
    }
    QTreeView::mouseMoveEvent(event);
}

void KDirOperatorDetailView::mouseReleaseEvent(QMouseEvent *event)
{
    // Reset the emblem selection
    if (m_isEmblemClicked) {
        m_isEmblemClicked = false;
    }
    if (isInSidePadding(event->pos()) && (event->button() != Qt::LeftButton || !isOnExpander(event->pos()))) {
        // Skip QTreeView, which would toggle an expander on release
        QAbstractItemView::mouseReleaseEvent(event);
        return;
    }
    QTreeView::mouseReleaseEvent(event);
}

void KDirOperatorDetailView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (isInSidePadding(event->pos()) && !isOnExpander(event->pos())) {
        // Background, like the empty area below the items
        mousePressEvent(event);
        return;
    }
    QTreeView::mouseDoubleClickEvent(event);
}

QModelIndex KDirOperatorDetailView::indexAt(const QPoint &point) const
{
    if (isInSidePadding(point)) {
        return QModelIndex();
    }
    return QTreeView::indexAt(point);
}

int KDirOperatorDetailView::sizeHintForColumn(int column) const
{
    int hint = QTreeView::sizeHintForColumn(column);
    if (column == lastVisibleColumn()) {
        hint += trailingPadding();
    }
    return hint;
}

void KDirOperatorDetailView::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto [contentLeft, contentRight] = contentRange();
    QRect leadingPadding = option.rect;
    QRect trailingPadding = option.rect;
    if (isRightToLeft()) {
        leadingPadding.setLeft(contentRight);
        trailingPadding.setRight(contentLeft - 1);
    } else {
        leadingPadding.setRight(contentLeft - 1);
        trailingPadding.setLeft(contentRight);
    }

    painter->save();
    painter->setClipRegion(QRegion(option.rect).subtracted(leadingPadding).subtracted(trailingPadding), Qt::IntersectClip);
    QTreeView::drawRow(painter, option, index);
    painter->restore();

    // The padding is not part of the item: no selection, hover or focus, whatever the style
    QStyleOptionViewItem paddingOption = option;
    paddingOption.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
    const int rowHeight = std::max(1, option.rect.height());
    paddingOption.features.setFlag(QStyleOptionViewItem::Alternate,
                                   alternatingRowColors() && ((option.rect.top() + verticalOffset()) / rowHeight) % 2);
    for (const QRect &padding : {leadingPadding, trailingPadding}) {
        if (padding.isEmpty()) {
            continue;
        }
        paddingOption.rect = padding;
        style()->drawPrimitive(QStyle::PE_PanelItemViewRow, &paddingOption, painter, this);
    }

    // The leading padding holds the top-level expanders and the branches of nested items
    if (!leadingPadding.isEmpty() && itemsExpandable() && indentation() > 0) {
        int level = 0;
        for (QModelIndex parent = index.parent(); parent.isValid() && parent != rootIndex(); parent = parent.parent()) {
            ++level;
        }
        const int branchesWidth = (level + 1) * indentation();
        const int position = columnViewportPosition(0);
        const QRect branches(isRightToLeft() ? position + columnWidth(0) - branchesWidth : position, option.rect.top(), branchesWidth, option.rect.height());
        painter->save();
        painter->setClipRect(leadingPadding, Qt::IntersectClip);
        drawBranches(painter, branches, index);
        painter->restore();
    }
}

void KDirOperatorDetailView::drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const
{
    // The flat view only uses the branch area as padding
    if (itemsExpandable()) {
        QTreeView::drawBranches(painter, rect, index);
    }
}

void KDirOperatorDetailView::setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags command)
{
    // A drag selection that starts in the padding selects the rows it covers
    const auto [contentLeft, contentRight] = contentRange();
    if (contentLeft >= contentRight) {
        QTreeView::setSelection(rect, command);
        return;
    }
    QRect contentSelection = rect.normalized();
    contentSelection.setLeft(std::clamp(contentSelection.left(), contentLeft, contentRight - 1));
    contentSelection.setRight(std::clamp(contentSelection.right(), contentLeft, contentRight - 1));
    QTreeView::setSelection(contentSelection, command);
}

int KDirOperatorDetailView::trailingPadding() const
{
    // The tree-only view is used in narrow side panels, where it scrolls horizontally instead
    return m_hideDetailColumns ? 0 : indentation();
}

int KDirOperatorDetailView::lastVisibleColumn() const
{
    for (int visual = header()->count() - 1; visual >= 0; --visual) {
        const int column = header()->logicalIndex(visual);
        if (!header()->isSectionHidden(column)) {
            return column;
        }
    }
    return -1;
}

std::pair<int, int> KDirOperatorDetailView::contentRange() const
{
    int rowLeft = std::numeric_limits<int>::max();
    int rowRight = std::numeric_limits<int>::min();
    for (int column = 0; column < header()->count(); ++column) {
        if (header()->isSectionHidden(column)) {
            continue;
        }
        const int position = columnViewportPosition(column);
        rowLeft = std::min(rowLeft, position);
        rowRight = std::max(rowRight, position + columnWidth(column));
    }
    if (rowLeft > rowRight) {
        return {0, 0};
    }

    const int leadingPadding = rootIsDecorated() ? indentation() : 0;
    if (isRightToLeft()) {
        return {rowLeft + trailingPadding(), rowRight - leadingPadding};
    }
    return {rowLeft + leadingPadding, rowRight - trailingPadding()};
}

bool KDirOperatorDetailView::isInSidePadding(const QPoint &pos) const
{
    const auto [contentLeft, contentRight] = contentRange();
    return pos.x() < contentLeft || pos.x() >= contentRight;
}

bool KDirOperatorDetailView::isOnExpander(const QPoint &pos) const
{
    // Top-level expanders sit in the leading padding
    const auto [contentLeft, contentRight] = contentRange();
    const bool inLeadingPadding = isRightToLeft() ? pos.x() >= contentRight : pos.x() < contentLeft;
    if (!itemsExpandable() || !inLeadingPadding) {
        return false;
    }
    const QModelIndex index = QTreeView::indexAt(pos);
    return index.isValid() && index.parent() == rootIndex() && model()->hasChildren(index.siblingAtColumn(0));
}

void KDirOperatorDetailView::currentChanged(const QModelIndex &current, const QModelIndex &previous)
{
    QTreeView::currentChanged(current, previous);
}

#include "moc_kdiroperatordetailview_p.cpp"
