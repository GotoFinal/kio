/*
    SPDX-FileCopyrightText: 2007 Peter Penz <peter.penz@gmx.at>

    SPDX-License-Identifier: LGPL-2.0-only
*/

#ifndef KDIROPERATORDETAILVIEW_P_H
#define KDIROPERATORDETAILVIEW_P_H

#include <KDirOperator>
#include <QTreeView>

#include <kfile.h>

/*!
 * Default detail view for KDirOperator using
 * custom resizing options and columns.
 * \internal
 */
class KDirOperatorDetailView : public QTreeView
{
    Q_OBJECT

public:
    explicit KDirOperatorDetailView(KDirOperator *dirOperator, QWidget *parent = nullptr);
    ~KDirOperatorDetailView() override;

    /*!
     * Displays either Detail, Tree or DetailTree modes.
     */
    virtual bool setViewMode(KFile::FileView viewMode);

    QModelIndex indexAt(const QPoint &point) const override;

protected:
    void initViewItemOption(QStyleOptionViewItem *option) const override;
    int sizeHintForColumn(int column) const override;
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override;
    void setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags command) override;

    bool event(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;

private:
    // Like Dolphin's details view, each row has empty side padding that acts as the view's
    // background, so there is always space to click to deselect or to get the folder's context menu.
    // The leading padding is the branch indentation, the trailing one is added to the last column.
    int trailingPadding() const;
    int lastVisibleColumn() const;
    std::pair<int, int> contentRange() const;
    bool isInSidePadding(const QPoint &pos) const;
    bool isOnExpander(const QPoint &pos) const;

    bool m_hideDetailColumns;
    bool m_isEmblemClicked;
    KDirOperator *m_dirOperator;
};

#endif
