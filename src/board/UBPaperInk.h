// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QPointer>
#include <QList>
#include <QString>
#include <QStringList>
#include <QIcon>
#include <QPointF>
#include <QCursor>
#include <QElapsedTimer>
class UBMainWindow;
class QWidget;
class QToolBar;
class QFrame;
class QToolButton;
class QLabel;
class QListWidget;
class QAction;
class QMenu;
class QTimer;
class QTabletEvent;
class UBPaperInk : public QObject {
    Q_OBJECT
public:
    explicit UBPaperInk(UBMainWindow *window);
    void rebuild();
    void applyPreferences();
    static QStringList defaultTools();
    static QString toolLabel(const QString &id);
    static QIcon toolIcon(const QString &id);
    static void editPaletteColour(QWidget *parent, int index, bool marker, bool darkBackground);
    void sync();
    static int optionRowHeight(bool touch) { return touch ? 48 : 38; }
    int optionsHeight() const;
protected:
    bool eventFilter(QObject *object,QEvent *event) override;
private:
    bool handleSpacePan(QObject *object, QEvent *event);
    bool mSpaceHeld = false, mPanning = false;
    QPointF mPanPoint;
    QCursor mSavedCursor;
    void layoutPanels();
    void layoutDrawingTools();
    void openOptions(const QString &action);
    void closeOptions();
    void selectOptionsTool();
    int optionsTool() const;
    void refreshPages();
    void goToPage(int index);
    void refreshPen();
    void adoptContextBars();
    void scheduleLayout();
    void buildSettingsMenu(QToolButton *button);
    bool routeTabletEvent(QWidget *receiver,QTabletEvent *event);
    QToolButton *button(QAction *source,const QString &label,QWidget *parent);
    UBMainWindow *mWindow;
    QWidget *mToolbarArea=nullptr;
    QFrame *mHeader=nullptr,*mDrawingTools=nullptr,*mToolOptions=nullptr,*mPages=nullptr;
    QLabel *mPageCount=nullptr;
    QListWidget *mPageList=nullptr;
    QToolButton *mPageToggle=nullptr,*mShapePicker=nullptr;
    QAction *mShapePickerAction=nullptr;
    QMenu *mSettingsMenu=nullptr,*mOverflowMenu=nullptr;
    QList<QToolButton*> mNavigationButtons,mColours,mWidths;
    bool mScheduled=false,mRefreshing=false,mPagesOpen=true,mClosing=false,mLibraryOpen=false;
    QString mDocumentId,mOptionsAction;
    QPointer<QToolButton> mHoverAnchor;
    QPointer<QWidget> mTabletTarget,mLastTabletTap;
    QPointer<QMenu> mTabletMenu;
    QPointer<QAction> mTabletMenuAction;
    QElapsedTimer mTabletTapTimer;
    QTimer *mHoverTimer=nullptr;
    bool mTabletUiGesture=false,mTabletDoubleClick=false;
};
