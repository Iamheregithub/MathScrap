// SPDX-License-Identifier: GPL-3.0-only
#include "UBPaperInk.h"
#include "core/UBInputActivity.h"
#include <QtWidgets>
#include <QSvgRenderer>
#include "gui/UBMainWindow.h"
#include "gui/UBStylusPalette.h"
#include "gui/UBDockPalette.h"
#include "core/UBApplication.h"
#include "core/UBApplicationController.h"
#include "core/UBSettings.h"
#include "board/UBBoardController.h"
#include "board/UBBoardView.h"
#include "board/UBBoardPaletteManager.h"
#include "gui/UBLeftPalette.h"
#include "gui/UBRightPalette.h"
#include "board/UBDrawingController.h"
#include "board/UBLessonTools.h"
#include "document/UBDocumentProxy.h"
#include "domain/UBGraphicsScene.h"
#include "adaptors/UBThumbnailAdaptor.h"
namespace {
QIcon inkIcon(const QString &name)
{
    static const QMap<QString,QString> paths={
        {"actionPen","M5 19l1-5L17 3l4 4L10 18z M14 6l4 4 M5 19l5-1"},
        {"actionMarker","M5 16l10-11 5 5-10 11z M3 21h8 M12 8l5 5"},
        {"actionEraser","M4 12l9-9 8 8-9 10H9z M8 17l8-8 M12 21h10"},
        {"actionPaperEraseAll","M4 10l7-7 7 7-7 7H9z M7 13l7-7 M3 21h18 M17 3l4 4 M21 3l-4 4"},
        {"actionSelector","M5 3l14 11-7 1-3 7z"},
        {"actionLine","M4 20L20 4"},{"actionTeachingDash","M4 20l3-3 M10 14l3-3 M16 8l4-4"},
        {"actionTeachingShapes","M3 4h12v12H3z M16 9a6 6 0 1 1-5 7"},
        {"actionLessonCover","M4 4h16v16H4z M8 8h8v8H8z"},
        {"actionText","M3 5h18 M12 5v16 M8 21h8"},
        {"actionHand","M7 12V6a1.5 1.5 0 0 1 3 0v6-8a1.5 1.5 0 0 1 3 0v8-6a1.5 1.5 0 0 1 3 0v7-5a1.5 1.5 0 0 1 3 0v8q-1 6-7 6-3 0-5-3l-4-5q-1-3 2-2l3 2"},
        {"actionUndo","M9 5L4 10l5 5 M4 10h10a5 5 0 0 1 0 10h-3"},
        {"actionRedo","M15 5l5 5-5 5 M20 10H10a5 5 0 0 0 0 10h3"},
        {"previous","M15 5l-7 7 7 7"},{"next","M9 5l7 7-7 7"},
        {"pages","M4 3h12v15H4z M8 21h12V7"},{"plus","M12 4v16 M4 12h16"},
        {"more","M5 12h.1 M12 12h.1 M19 12h.1"},{"close","M5 5l14 14 M19 5L5 19"},
        {"lesson","M3 4h18v14H3z M8 22l4-4 4 4 M7 9h10 M7 13h6"},
        {"settings","M10 2h4l.5 3 2 1 2.5-1 2 3.5-2 2v3l2 2-2 3.5-2.5-1-2 1-.5 3h-4l-.5-3-2-1-2.5 1-2-3.5 2-2v-3l-2-2 2-3.5 2.5 1 2-1z M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8"},
        {"actionTeachingGraphDesk","M4 3v17h17 M5 17l5-8 5 5 5-10"},
        {"actionTeachingFunctions","M2 9h7 M3 21q3 1 4-6L9 5q1-4 4-3 M14 6q-5 6 0 12 M21 6q3 6 0 12 M16 9l4 6 M20 9l-4 6"},
        {"actionDocument","M3 7h7l2-3h8v16H3z M8 10h8v7H8z"},
        {"actionPlay","M7 4l13 8-13 8z"},
        {"actionZoomIn","M10 3a7 7 0 1 0 0 14 7 7 0 0 0 0-14 M15 15l6 6 M7 10h6 M10 7v6"},
        {"actionZoomOut","M10 3a7 7 0 1 0 0 14 7 7 0 0 0 0-14 M15 15l6 6 M7 10h6"},
        {"actionPointer","M12 2v5 M12 17v5 M2 12h5 M17 12h5 M12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8"},
        {"actionCapture","M3 8V3h5 M16 3h5v5 M21 16v5h-5 M8 21H3v-5 M7 7h10v10H7z"},
        {"actionVirtualKeyboard","M2 5h20v14H2z M6 9h1 M11 9h1 M16 9h1 M6 13h1 M11 13h1 M16 13h1 M7 16h10"},
        {"actionSnap","M5 3v10a7 7 0 0 0 14 0V3h-4v10a3 3 0 0 1-6 0V3z M5 7h4 M15 7h4"},
        {"documentWarning","M12 3l10 18H2z M12 9v5 M12 17v.3"},
        {"documentCurrent","M5 2h9l5 5v15H5z M14 2v6h5 M8 14l3 3 5-6"},
        {"documentFolder","M2 6h8l2 2h10v12H2z"},
        {"documentLibrary","M4 4v16 M9 4v16 M14 5l5 15"},
        {"sortAscending","M6 20V4 M2 8l4-4 4 4 M13 6h3 M13 12h5 M13 18h8"},
        {"sortDescending","M6 4v16 M2 16l4 4 4-4 M13 6h8 M13 12h5 M13 18h3"},
        {"actionNewDocument","M5 2h9l5 5v15H5z M14 2v6h5 M8 14h8 M12 10v8"},
        {"actionNewFolder","M2 6h8l2 2h10v12H2z M9 14h6 M12 11v6"},
        {"actionImport","M4 15v6h16v-6 M12 2v14 M7 11l5 5 5-5"},
        {"actionExport","M4 15v6h16v-6 M12 16V2 M7 7l5-5 5 5"},
        {"actionRename","M4 16L17 3l4 4L8 20l-5 1z M14 6l4 4 M12 21h9"},
        {"actionAddDocumentToFavorites","M12 2l3 6 7 1-5 5 1 7-6-3-6 3 1-7-5-5 7-1z"},
        {"actionDuplicate","M8 8h13v13H8z M4 16H3V3h13v1"},
        {"actionDelete","M3 6h18 M9 6V3h6v3 M6 6l1 15h10l1-15 M10 10v7 M14 10v7"},
        {"actionOpen","M3 18V5h7l2 3h7v3 M3 20l3-9h16l-3 9z"},
        {"actionAddToWorkingDocument","M3 3h18v14H3z M8 22l4-5 4 5 M9 10h6 M12 7v6"},
        {"actionDocumentAdd","M8 2h12v16 M4 6h13v16H4z M7 14h7 M10.5 10.5v7"},
        {"actionNewPage","M12 4v16 M4 12h16"},
        {"leaf","M5 19Q0 6 19 3q2 15-14 16z M5 19L16 6"}
    };
    const QString path=paths.value(name,paths.value("more"));QIcon icon;
    for(auto mode:{QIcon::Normal,QIcon::Disabled}){
        const QString colour=mode==QIcon::Disabled?"#b4afa5":"#243b3b";
        const auto svg=QString("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'><path d='%1' fill='none' stroke='%2' stroke-width='1.65' stroke-linecap='round' stroke-linejoin='round'/></svg>").arg(path,colour).toUtf8();
        QSvgRenderer renderer(svg);QPixmap pix(64,64);pix.fill(Qt::transparent);QPainter p(&pix);renderer.render(&p);p.end();icon.addPixmap(pix,mode);
    }
    return icon;
}
QIcon penIcon()
{
    auto settings = UBSettings::settings();
    auto colour = settings->penColors(settings->isDarkBackground()).value(settings->penColorIndex(), QColor(Qt::black));
    colour.setAlpha(255);
    QPixmap pix = inkIcon("actionPen").pixmap(64,64);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#7e918c"), 2));
    p.setBrush(colour);
    p.drawEllipse(QRectF(35,35,27,27));
    p.end();
    return QIcon(pix);
}
QIcon pageIcon(const QPixmap &pix)
{
    QIcon icon;icon.addPixmap(pix,QIcon::Normal);icon.addPixmap(pix,QIcon::Selected);icon.addPixmap(pix,QIcon::Active);return icon;
}
// Paint the paper inside the frame rather than letting IconMode fill its edges.
class PaperPageDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &index) const override {
        p->save();p->setRenderHint(QPainter::Antialiasing);
        const bool selected=o.state&QStyle::State_Selected;
        const QRect frame=o.rect.adjusted(1,1,-1,-1);
        p->setPen(QPen(QColor(selected?"#328579":"#ded8cc"),selected?2:1));
        p->setBrush(QColor(selected?"#dceae4":"#f1ecdf"));p->drawRoundedRect(frame,7,7);
        const QRect preview=frame.adjusted(9,9,-9,-26);
        const QPixmap pix=qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).pixmap(QSize(236,164));
        if(!pix.isNull()){
            const QSize size=pix.size().scaled(preview.size(),Qt::KeepAspectRatio);
            const QRect paper(preview.center()-QPoint(size.width()/2,size.height()/2),size);
            p->drawPixmap(paper,pix);p->setPen(QColor("#e5e0d6"));p->setBrush(Qt::NoBrush);p->drawRect(paper.adjusted(0,0,-1,-1));
        }
        p->setPen(QColor(selected?"#135a51":"#53625b"));
        p->drawText(QRect(frame.left(),frame.bottom()-22,frame.width(),20),Qt::AlignCenter,index.data().toString());p->restore();
    }
};
QString toolbarStyle()
{
    return "QFrame#paperTopBar,QFrame#paperToolOptions,QToolBar#lessonCoverToolbar,QToolBar#lessonShapeToolbar "
           "{background:#f8f5ec;border:0;border-bottom:1px solid #ded8cc;}"
           "QToolBar {spacing:3px;padding:3px 8px;}"
           "QToolBar#lessonCoverToolbar,QToolBar#lessonShapeToolbar {padding:2px;} QToolBar#lessonShapeToolbar QToolButton {padding:1px;}"
           "QToolButton {background:transparent;border:1px solid transparent;border-radius:9px;color:#273b3b;padding:5px;} QToolButton:hover {background:#eee9dd;} QToolButton:checked {background:#dceae4;border-color:#77a99a;} QToolButton:pressed {background:#c9ded4;} QLabel {color:#56625b;background:transparent;}";
}
}
QStringList UBPaperInk::defaultTools(){return {"actionSelector","actionPen","actionMarker","actionEraser","actionPaperEraseAll","actionLine","actionTeachingShapes","actionLessonCover","actionText","actionTeachingFunctions","actionZoomIn"};}
QString UBPaperInk::toolLabel(const QString &id){
    const QMap<QString,QString> names={{"actionSelector",tr("Select")},{"actionPen",tr("Pen")},{"actionMarker",tr("Highlight")},{"actionEraser",tr("Eraser")},{"actionPaperEraseAll",tr("Erase All")},{"actionLine",tr("Line")},{"actionTeachingShapes",tr("Shapes")},{"actionLessonCover",tr("Cover")},{"actionText",tr("Text")},{"actionTeachingFunctions",tr("Functions")},{"actionZoomIn",tr("Zoom In")},{"actionZoomOut",tr("Zoom Out")}};
    return names.value(id);
}
QIcon UBPaperInk::toolIcon(const QString &id)
{
    // Tree views request the same decorations for every visible row.
    static QMap<QString,QIcon> cache;
    if (!cache.contains(id)) cache.insert(id, inkIcon(id));
    return cache.value(id);
}
void UBPaperInk::applyPreferences(){
    // Applying customization rebuilds the buttons. Cancel any pending hover
    // before its button is destroyed, and close options opened by the old setting.
    closeOptions();mHoverAnchor=nullptr;
    mPagesOpen=UBSettings::settings()->value("Teaching/PaperInkPages",true).toBool();
    mPageToggle->setChecked(mPagesOpen);rebuild();sync();
}
QToolButton *UBPaperInk::button(QAction *source,const QString &label,QWidget *parent)
{
    auto b=new QToolButton(parent);b->setFocusPolicy(Qt::NoFocus);b->setObjectName("paper-"+source->objectName());b->setAutoRaise(true);
    auto dash=source->objectName()=="actionLine"?mWindow->findChild<QAction*>("actionTeachingDash"):nullptr;
    const bool zoom = source == mWindow->actionZoomIn || source == mWindow->actionZoomOut;
    auto proxy=new QAction(b);proxy->setText(label);proxy->setToolTip(source->toolTip());
    auto update=[this,source,proxy,label,dash]{
        const bool dashed=dash&&UBSettings::settings()->value("Teaching/DashedLines",false).toBool();
        proxy->setText(dashed ? tr("Dashed") : label);
        proxy->setIcon(source == mWindow->actionPen ? penIcon()
            : inkIcon(dashed ? QString("actionTeachingDash") : source->objectName()));
        proxy->setToolTip(source->toolTip());
        proxy->setEnabled(source->isEnabled());proxy->setCheckable(source->isCheckable());
        proxy->setChecked((source->isChecked()||(dash&&dash->isChecked())));
    };
    connect(source,&QAction::changed,b,update);if(dash)connect(dash,&QAction::changed,b,update);
    connect(proxy,&QAction::triggered,this,[this,source,b,dash,zoom,update]{
        const bool same=mOptionsAction==source->objectName()&&UBDrawingController::drawingController()->stylusTool()==optionsTool();
        if (zoom && source->isChecked())
            mWindow->actionSelector->trigger();
        else if(dash&&UBSettings::settings()->value("Teaching/DashedLines",false).toBool())dash->trigger();else source->trigger();
        // A presentation action can toggle without the exclusive native action
        // emitting changed(). Always reconcile the visible selection state.
        update();
        if(b->property("paperOptions").toBool()){if(same)closeOptions();else openOptions(source->objectName());}
    });update();
    b->setDefaultAction(proxy);if(source->menu()){b->setMenu(source->menu());b->setPopupMode(QToolButton::InstantPopup);}b->setIconSize(QSize(26,26));return b;
}
UBPaperInk::UBPaperInk(UBMainWindow *window):QObject(window),mWindow(window)
{
    auto eraseAll=new QAction(tr("Erase All"),window);
    eraseAll->setObjectName("actionPaperEraseAll");
    eraseAll->setIcon(inkIcon("actionPaperEraseAll"));
    eraseAll->setToolTip(tr("Erase all handwriting and highlighting on this page. Undo restores it."));
    connect(eraseAll,&QAction::triggered,this,[this]{
        closeOptions();
        if(auto scene=UBApplication::boardController->activeScene()){
            scene->cancelCircleErase();
            UBApplication::boardController->clearSceneAnnotation();
        }
    });
    // Add the new button beside Eraser in existing customized tool orders.
    auto order=UBSettings::settings()->value("Teaching/BottomOrder",defaultTools()).toStringList();
    if(!order.contains("actionPaperEraseAll")){
        order.insert(qMax(0,order.indexOf("actionEraser")+1),"actionPaperEraseAll");
        UBSettings::settings()->setValue("Teaching/BottomOrder",order);
    }
    setObjectName("paperInk");mWindow->setProperty("paperInk",true);
    auto settings=UBSettings::settings();mPagesOpen=settings->value("Teaching/PaperInkPages",true).toBool();
    if(!settings->value("Teaching/CombinedLineButton",false).toBool()){
        const bool visible=settings->value("Teaching/Bottom/actionLine",true).toBool()||settings->value("Teaching/Bottom/actionTeachingDash",false).toBool();
        settings->setValue("Teaching/Bottom/actionLine",visible);settings->setValue("Teaching/Bottom/actionTeachingDash",false);
        auto order=settings->value("Teaching/BottomOrder").toStringList();
        if(!order.contains("actionLine")&&order.contains("actionTeachingDash"))order[order.indexOf("actionTeachingDash")]=QString("actionLine");
        order.removeAll("actionTeachingDash");if(!order.isEmpty())settings->setValue("Teaching/BottomOrder",order);
        settings->setValue("Teaching/CombinedLineButton",true);settings->save();
    }
    auto view=UBApplication::boardController->controlView();
    // Keep legacy actions registered for shortcuts, menus and saved preferences.
    // A zero-height presentation removes the ribbon without hiding Board mode.
    view->setFrameShape(QFrame::NoFrame);view->setStyleSheet("UBBoardView{background:#f0ece2;border:0;}");
    mWindow->addToolBar(Qt::TopToolBarArea,mWindow->boardToolBar);mWindow->boardToolBar->setMaximumHeight(0);mWindow->boardToolBar->setMaximumWidth(0);
    mWindow->teachingTabs()->tabBar()->hide();
    mWindow->teachingTabs()->setStyleSheet("QTabWidget::pane{border:0;background:#f0ece2;}");
    for(const auto &id:QStringList{"actionPen","actionMarker","actionEraser","actionSelector","actionLine","actionTeachingDash","actionTeachingShapes","actionLessonCover","actionText","actionHand","actionUndo","actionRedo","actionTeachingGraphDesk"})
        if(auto a=mWindow->findChild<QAction*>(id))a->setIcon(inkIcon(id));
    mWindow->setStyleSheet(mWindow->styleSheet()+QString(
        "QMainWindow{background:#f8f5ec;} QMenu {background:#fffdf7;color:#263c3b;border:1px solid #d8d2c5;padding:6px;font-size:13px;} QMenu::item{background:transparent;padding:8px 25px;border-radius:5px;} QMenu::item:selected{background:#dceae4;} QMenu::separator{height:1px;background:#e4ded2;margin:5px;} QDialog{background:#f7f3e9;} QDialog QLabel,QDialog QCheckBox{color:#263c3b;} QDialog QListWidget{background:#fffdf7;border:1px solid #d8d2c5;border-radius:8px;selection-background-color:#dceae4;selection-color:#263c3b;} QDialog QPushButton{background:#fffdf7;border:1px solid #d4cebf;border-radius:7px;padding:7px 14px;}"));
    mToolbarArea = new QWidget(mWindow);
    auto toolbarLayout = new QVBoxLayout(mToolbarArea);
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->setSpacing(0);
    mWindow->setMenuWidget(mToolbarArea);
    mToolbarArea->setAttribute(Qt::WA_NoMousePropagation);

    auto header = mHeader = new QFrame(mToolbarArea);
    header->setObjectName("paperTopBar");
    header->setStyleSheet(toolbarStyle());
    auto headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(8, 3, 8, 3);
    headerLayout->setSpacing(1);
    toolbarLayout->addWidget(header);

    auto documents = button(mWindow->actionDocument, tr("Documents"), header);
    documents->setObjectName("paperDocuments");
    documents->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    documents->setToolTip(tr("Open your lesson documents"));
    headerLayout->addWidget(documents);

    auto addNavigation = [header, headerLayout](const QString &id, const QString &label, const QIcon &icon) {
        auto action = new QAction(icon, label, header);
        action->setObjectName(id);
        action->setCheckable(true);
        auto button = new QToolButton(header);
        button->setDefaultAction(action);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIconSize(QSize(22, 22));
        headerLayout->addWidget(button);
        return action;
    };
    auto lesson = addNavigation("paperLesson", tr("Lesson"), inkIcon("lesson"));
    lesson->setChecked(true);
    connect(lesson, &QAction::triggered, this, [this, lesson] {
        mWindow->teachingTabs()->setCurrentIndex(0);
        lesson->setChecked(true);
    });
    auto graph = addNavigation("paperGraphDesk", tr("GraphDesk"), inkIcon("actionTeachingGraphDesk"));
    connect(graph, &QAction::triggered, this, [this, graph] {
        mWindow->findChild<QAction*>("actionTeachingGraphDesk")->trigger();
        graph->setChecked(mWindow->teachingTabs()->currentIndex() != 0);
    });

    mDrawingTools = new QFrame(header);
    mDrawingTools->setObjectName("paperDrawingTools");
    mDrawingTools->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    mDrawingTools->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(mDrawingTools, &QWidget::customContextMenuRequested, this, [this] {
        mWindow->findChild<QAction*>("actionTeachingCustomize")->trigger();
    });
    auto drawingLayout = new QHBoxLayout(mDrawingTools);
    // Let the row shrink before the navigation controls. Hidden tools go in Settings.
    drawingLayout->setSizeConstraint(QLayout::SetNoConstraint);
    drawingLayout->setContentsMargins(0, 0, 0, 0);
    drawingLayout->setSpacing(2);
    headerLayout->addWidget(mDrawingTools, 1);
    // Keep right-hand navigation at the edge when GraphDesk hides drawing tools.
    headerLayout->addStretch();

    for (auto action : {mWindow->actionUndo, mWindow->actionRedo})
        headerLayout->addWidget(button(action, QString(), header));

    auto zoom = new QToolButton(header);
    zoom->setObjectName("paperZoomPercent");
    zoom->setToolTip(tr("Reset zoom"));
    zoom->setFocusPolicy(Qt::NoFocus);
    zoom->setFixedWidth(zoom->fontMetrics().horizontalAdvance("1000%") + 15);
    auto board = UBApplication::boardController;
    const auto refreshZoom = [zoom, board] {
        zoom->setText(QString::number(qRound(100 * board->currentZoom())) + "%");
    };
    connect(board, &UBBoardController::zoomChanged, zoom, refreshZoom);
    connect(board, &UBBoardController::activeSceneChanged, zoom, refreshZoom);
    connect(zoom, &QToolButton::clicked, board, [board] { board->zoomRestore(); });
    connect(mWindow->teachingTabs(), &QTabWidget::currentChanged, zoom, [zoom](int index) { zoom->setVisible(index == 0); });
    refreshZoom();
    headerLayout->addWidget(zoom);
    mPageToggle = new QToolButton(header);
    mPageToggle->setIcon(inkIcon("pages"));
    mPageToggle->setToolTip(tr("Show or hide pages"));
    mPageToggle->setCheckable(true);
    mPageToggle->setChecked(mPagesOpen);
    headerLayout->addWidget(mPageToggle);
    connect(mPageToggle, &QToolButton::clicked, this, [this](bool open) {
        mPagesOpen = open;
        UBSettings::settings()->setValue("Teaching/PaperInkPages", open);
        UBSettings::settings()->save();
        layoutPanels();
    });
    auto previous = new QToolButton(header);
    previous->setIcon(inkIcon("previous"));
    previous->setToolTip(tr("Previous page"));
    headerLayout->addWidget(previous);
    connect(previous, &QToolButton::clicked, this, [this] {
        auto board = UBApplication::boardController;
        if (board->activeSceneIndex() > 0)
            goToPage(board->activeSceneIndex() - 1);
    });
    mPageCount = new QLabel(header);
    mPageCount->setMinimumWidth(50);
    mPageCount->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(mPageCount);
    auto next = new QToolButton(header);
    next->setIcon(inkIcon("next"));
    next->setToolTip(tr("Next page"));
    headerLayout->addWidget(next);
    connect(next, &QToolButton::clicked, this, [this] {
        auto board = UBApplication::boardController;
        if (board->selectedDocument() && board->activeSceneIndex() + 1 < board->selectedDocument()->pageCount())
            goToPage(board->activeSceneIndex() + 1);
    });
    auto menu = new QToolButton(header);
    menu->setObjectName("paperMenu");
    menu->setIcon(inkIcon("settings"));
    menu->setToolTip(tr("Settings & more"));
    menu->setAccessibleName(tr("Settings & more"));
    menu->setPopupMode(QToolButton::InstantPopup);
    buildSettingsMenu(menu);
    headerLayout->addWidget(menu);
    auto functions = mWindow->findChild<QAction*>("actionTeachingFunctions");
    connect(functions->menu(), &QMenu::aboutToShow, this, &UBPaperInk::closeOptions);
    mNavigationButtons = header->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);

    mPages=new QFrame(view);mPages->setObjectName("paperPages");auto pl=new QVBoxLayout(mPages);pl->setContentsMargins(12,14,12,12);pl->setSpacing(10);
    auto title=new QLabel(tr("Pages"));title->setStyleSheet("font-size:14px;font-weight:600;color:#344a43;");pl->addWidget(title);
    mPageList=new QListWidget;mPageList->setObjectName("paperPageList");mPageList->setItemDelegate(new PaperPageDelegate(mPageList));mPageList->setViewMode(QListView::IconMode);mPageList->setFlow(QListView::TopToBottom);mPageList->setWrapping(false);mPageList->setMovement(QListView::Static);mPageList->setResizeMode(QListView::Adjust);mPageList->setIconSize(QSize(118,82));mPageList->setSpacing(7);mPageList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);pl->addWidget(mPageList);
    mPages->setStyleSheet("QFrame#paperPages{background:#f6f2e8;border:0;border-right:1px solid #ded8cc;} QListWidget{background:transparent;border:0;color:#53625b;outline:0;} QListWidget::item{background:#fffdf8;border:1px solid #ded8cc;border-radius:7px;padding:5px;} QListWidget::item:selected{border:2px solid #328579;background:#dceae4;color:#135a51;} QToolButton{background:#fffdf8;border:1px solid #ded8cc;border-radius:8px;padding:8px;}");
    auto add=button(mWindow->actionNewPage,tr("Add page"),mPages);add->setIcon(inkIcon("plus"));add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);pl->addWidget(add);
    connect(mPageList,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){goToPage(item->data(Qt::UserRole).toInt());});
    mToolOptions = new QFrame(mToolbarArea);
    mToolOptions->setObjectName("paperToolOptions");
    mToolOptions->setStyleSheet(toolbarStyle());
    auto optionsLayout = new QHBoxLayout(mToolOptions);
    optionsLayout->setContentsMargins(8, 3, 8, 3);
    optionsLayout->setSpacing(3);
    for (int i = 0; i < 10; ++i) {
        auto swatch = new QToolButton(mToolOptions);
        swatch->setFocusPolicy(Qt::NoFocus);
        swatch->setObjectName(QString("paperColour%1").arg(i));
        swatch->setCheckable(true);
        swatch->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(swatch, &QWidget::customContextMenuRequested, this, [this, i] {
            editPaletteColour(mWindow, i, optionsTool() == UBStylusTool::Marker,
                              UBSettings::settings()->isDarkBackground());
        });
        mColours.append(swatch);
        optionsLayout->addWidget(swatch);
        connect(swatch, &QToolButton::clicked, this, [this, i] {
            selectOptionsTool();
            UBApplication::boardController->setColorIndex(i);
        });
    }
    for (int i = 0; i < 3; ++i) {
        auto width = new QToolButton(mToolOptions);
        width->setFocusPolicy(Qt::NoFocus);
        width->setObjectName(QString("paperWidth%1").arg(i));
        width->setCheckable(true);
        width->setIconSize(QSize(24, 14));
        mWidths.append(width);
        optionsLayout->addWidget(width);
        connect(width, &QToolButton::clicked, this, [this, i] {
            selectOptionsTool();
            auto dc = UBDrawingController::drawingController();
            if (dc->stylusTool() == UBStylusTool::Eraser)
                dc->setEraserWidthIndex(i);
            else
                dc->setLineWidthIndex(i);
            refreshPen();
        });
    }
    optionsLayout->addStretch();
    toolbarLayout->addWidget(mToolOptions);
    mToolOptions->hide();

    mHoverTimer = new QTimer(this);
    mHoverTimer->setSingleShot(true);
    mHoverTimer->setInterval(280);
    connect(mHoverTimer, &QTimer::timeout, this, [this] {
        if (mHoverAnchor && mHoverAnchor->isVisible() && mHoverAnchor->underMouse()
            && !mTabletUiGesture && QApplication::mouseButtons() == Qt::NoButton
            && UBSettings::settings()->value("Teaching/PenTrayHover", false).toBool())
            openOptions(mHoverAnchor->property("paperSource").toString());
    });
    for(auto bar:mWindow->findChildren<UBDockPalette*>())bar->setBackgroundBrush(QColor("#f1ecdf"));
    connect(mWindow->boardToolBar,&QToolBar::visibilityChanged,this,[this](bool){sync();});
    connect(mWindow->teachingTabs(),&QTabWidget::currentChanged,this,[this,lesson,graph](int index){lesson->setChecked(index==0);graph->setChecked(index!=0);sync();});
    connect(UBApplication::boardController,&UBBoardController::activeSceneChanged,this,[this]{closeOptions();refreshPages();sync();});
    auto dc=UBDrawingController::drawingController();
    connect(dc,&UBDrawingController::stylusToolChanged,this,[this](int,int){closeOptions();sync();});
    connect(dc,&UBDrawingController::colorIndexChanged,this,[this](int){refreshPen();});connect(dc,&UBDrawingController::lineWidthIndexChanged,this,[this](int){refreshPen();});connect(dc,&UBDrawingController::colorPaletteChanged,this,&UBPaperInk::refreshPen);
    auto timer=new QTimer(this);timer->setInterval(3000);connect(timer,&QTimer::timeout,this,[this]{if(mPages->isVisible())refreshPages();});timer->start();
    connect(qApp,&QCoreApplication::aboutToQuit,this,[this,timer]{mClosing=true;timer->stop();qApp->removeEventFilter(this);});
    connect(view,&QObject::destroyed,this,[this]{mClosing=true;});
    qApp->installEventFilter(this);adoptContextBars();if(auto lesson=mWindow->findChild<UBLessonTools*>())lesson->applyTouchMode();rebuild();refreshPages();sync();
}
void UBPaperInk::adoptContextBars()
{
    for (const auto &name : {"lessonShapeToolbar", "lessonCoverToolbar"}) {
        auto bar = mWindow->findChild<QToolBar*>(name);
        mWindow->removeToolBarBreak(bar);
        mWindow->removeToolBar(bar);
        mToolbarArea->layout()->addWidget(bar);
        bar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        bar->setProperty("lessonOriginalStyle", toolbarStyle());
        bar->setProperty("lessonOriginalIconSize", QSize(22, 22));
        bar->setIconSize(QSize(22, 22));
        bar->setStyleSheet(toolbarStyle());
        bar->hide();
    }
}

void UBPaperInk::editPaletteColour(QWidget *parent, int index, bool marker, bool darkBackground)
{
    auto settings = UBSettings::settings();
    const auto colours = marker ? settings->markerColors(darkBackground) : settings->penColors(darkBackground);
    if (index < 0 || index >= colours.size())
        return;

    QColorDialog dialog(colours.at(index), parent);
    dialog.setObjectName("paperPaletteColourDialog");
    dialog.setWindowTitle(tr("Change palette colour"));
    dialog.setOption(QColorDialog::DontUseNativeDialog);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedColor() == colours.at(index))
        return;

    auto drawing = UBDrawingController::drawingController();
    if (marker)
        drawing->setMarkerColor(darkBackground, dialog.selectedColor(), index);
    else
        drawing->setPenColor(darkBackground, dialog.selectedColor(), index);
    settings->save();
}
void UBPaperInk::buildSettingsMenu(QToolButton *button)
{
    mSettingsMenu=new QMenu(button);mSettingsMenu->setObjectName("paperSettingsMenu");button->setMenu(mSettingsMenu);
    auto category=[this](const QString &title,const QString &name){auto menu=mSettingsMenu->addMenu(title);menu->setObjectName(name);return menu;};
    auto add=[this](QMenu *menu,const QStringList &ids){for(const auto &id:ids)if(auto action=mWindow->findChild<QAction*>(id))menu->addAction(action);};
    auto edit=category(tr("Edit"),"paperEditMenu");add(edit,{"actionCut","actionCopy","actionPaste"});
    auto page=category(tr("Page and paper"),"paperPageMenu");
    add(page,{"actionNewPage","actionDuplicatePage","actionImportPage","actionBackgrounds"});
    auto size=page->addMenu(tr("Page size"));add(size,{"actionWidePageSize","actionRegularPageSize","actionCustomPageSize"});
    page->addSeparator();add(page,{"actionClearPage"});
    auto view=category(tr("View"),"paperViewMenu");
    auto pages=view->addAction(tr("Pages sidebar"));pages->setCheckable(true);pages->setChecked(mPagesOpen);
    connect(pages,&QAction::triggered,this,[this](bool open){if(mPageToggle->isChecked()!=open)mPageToggle->click();});
    connect(mPageToggle,&QToolButton::toggled,pages,&QAction::setChecked);
    auto library=view->addAction(tr("Library"));library->setObjectName("paperLibrary");library->setCheckable(true);library->setChecked(mLibraryOpen);
    connect(library,&QAction::triggered,this,[this](bool show){mLibraryOpen=show;UBApplication::boardController->paletteManager()->rightPalette()->setVisible(show);});
    auto zoom=view->addMenu(tr("Zoom"));add(zoom,{"actionTeachingZoomIn","actionTeachingZoomOut","actionTeachingZoomReset"});
    auto documents=category(tr("Documents and versions"),"paperDocumentsMenu");add(documents,{"actionDocument"});documents->addSeparator();add(documents,{"actionLessonHistory","actionLessonSaveVersion"});
    auto workspace=category(tr("Workspace"),"paperWorkspaceMenu");add(workspace,{"actionTeachingCustomize","actionPreferences"});
    auto presentation=category(tr("Presentation"),"paperPresentationMenu");add(presentation,{"actionMultiScreen","actionHideApplication","actionSleep","actionPodcast"});
    auto help=category(tr("Help"),"paperHelpMenu");add(help,{"actionOpenTutorial","actionHintsAndTips"});
    if(!UBSettings::settings()->appHideCheckForSoftwareUpdate->get().toBool())add(help,{"actionCheckUpdate"});
    mOverflowMenu=category(tr("Toolbar overflow"),"paperToolbarOverflow");mOverflowMenu->menuAction()->setVisible(false);
    mSettingsMenu->addSeparator();add(mSettingsMenu,{"actionQuit"});
}

void UBPaperInk::rebuild()
{
    if(mClosing)return;
    closeOptions();
    if(mOverflowMenu){mOverflowMenu->clear();mOverflowMenu->menuAction()->setVisible(false);}
    auto layout=qobject_cast<QHBoxLayout*>(mDrawingTools->layout());while(auto item=layout->takeAt(0)){delete item->widget();delete item;}
    const QStringList defaults=defaultTools();
    QStringList order=UBSettings::settings()->value("Teaching/BottomOrder",defaults).toStringList();order.removeDuplicates();for(const auto &id:defaults)if(!order.contains(id))order<<id;
    const bool touch=UBSettings::settings()->value("Teaching/TouchFriendly",false).toBool();
    const int optionsHeight = optionRowHeight(touch);
    mToolOptions->setFixedHeight(optionsHeight);
    mWindow->findChild<QToolBar*>("lessonCoverToolbar")->setFixedHeight(optionsHeight);
    if (!order.contains("actionZoomOut"))
        order.append("actionZoomOut");
    for (auto navigation : mNavigationButtons)
        navigation->setMinimumSize(touch ? QSize(42, 42) : QSize(32, 32));
    for(const auto &id:order){if(id=="actionTeachingDash"||id=="actionPointer")continue;auto source=mWindow->findChild<QAction*>(id);if(!source)continue;
        const bool show=UBSettings::settings()->value("Teaching/Bottom/"+id,defaults.contains(id)).toBool();
        if(!show||!defaults.contains(id)&&!UBSettings::settings()->value("Teaching/Bottom/"+id).isValid()){continue;}
        const auto label = toolLabel(id);
        auto b = button(source, label.isEmpty() ? source->text() : label, mDrawingTools);
        b->setIconSize(touch ? QSize(28, 28) : QSize(22, 22));
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        const int minimumLabelWidth = id == "actionLine" ? (touch ? 62 : 53) : 0;
        b->setProperty("paperLabelWidth", qMax(minimumLabelWidth, b->sizeHint().width()));
        b->setProperty("paperLabelHeight", qMax(touch ? 53 : 43, b->sizeHint().height()));
        layout->addWidget(b);
        const bool hasOptions = id == "actionSelector" || id == "actionPen" || id == "actionMarker"
                                || id == "actionEraser" || id == "actionLine";
        b->setProperty("paperOptions", hasOptions);
        b->setProperty("paperSource", id);
        if(source==mWindow->actionLine)b->setToolTip(tr("Line: double-click to switch solid / dashed"));
    }
    layout->addStretch();
    layoutDrawingTools();
    refreshPen();
}
void UBPaperInk::refreshPen()
{
    if(mClosing)return;
    auto dc=UBDrawingController::drawingController();auto s=UBSettings::settings();const int tool=optionsTool();
    const bool touch=s->value("Teaching/TouchFriendly",false).toBool();
    if (auto pen = mDrawingTools->findChild<QToolButton*>("paper-actionPen"))
        pen->defaultAction()->setIcon(penIcon());
    const auto colours=tool==UBStylusTool::Marker?s->markerColors(s->isDarkBackground()):s->penColors(s->isDarkBackground());
    for(int i=0;i<mColours.size()&&i<colours.size();++i){mColours[i]->setFixedSize(touch?39:31,touch?42:32);mColours[i]->setIconSize(touch?QSize(28,28):QSize(22,22));QPixmap pix(44,44);pix.fill(Qt::transparent);QPainter p(&pix);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor("#b8b2a5"),1));auto c=colours[i];c.setAlpha(255);p.setBrush(c);p.drawEllipse(QRectF(3,3,38,38));p.end();mColours[i]->setIcon(QIcon(pix));mColours[i]->setChecked((tool==UBStylusTool::Marker?s->markerColorIndex():s->penColorIndex())==i);mColours[i]->setToolTip(tr("%1 · Right-click to change").arg(colours[i].name()));mColours[i]->setVisible(tool!=UBStylusTool::Eraser);}
    const QString mode=tool==UBStylusTool::Marker?"marker":tool==UBStylusTool::Line?(s->value("Teaching/DashedLines",false).toBool()?"dashed":"solid"):"pen";
    const int colourIndex=tool==UBStylusTool::Marker?s->markerColorIndex():s->penColorIndex();
    const QString colourKey=colours.value(colourIndex).name(QColor::HexRgb).mid(1);
    const int remembered=s->value("Teaching/ColourWidths/"+mode+"/"+colourKey,s->value("Teaching/ColourWidthDefaults/"+mode,0)).toInt();
    const auto widthLabels = tool == UBStylusTool::Eraser
        ? QStringList{tr("Small"), tr("Medium"), tr("Large")}
        : QStringList{tr("Thin"), tr("Medium"), tr("Thick")};
    const int selectedWidth = tool == UBStylusTool::Eraser ? s->eraserWidthIndex() : remembered;
    for (int i = 0; i < mWidths.size(); ++i) {
        auto width = mWidths[i];
        width->setVisible(tool != UBStylusTool::Selector);
        width->setFixedSize(touch ? 43 : 36, touch ? 42 : 32);
        width->setToolTip(widthLabels.at(i));
        width->setAccessibleName(widthLabels.at(i));
        QPixmap pix(96, 36);
        pix.fill(Qt::transparent);
        QPainter painter(&pix);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#273b3b"), 2. + i * 3, Qt::SolidLine, Qt::RoundCap));
        QPainterPath stroke;
        stroke.moveTo(10, 24);
        stroke.cubicTo(32, 2, 60, 34, 86, 12);
        painter.drawPath(stroke);
        painter.end();
        width->setIcon(QIcon(pix));
        width->setChecked(selectedWidth == i);
    }
}
void UBPaperInk::goToPage(int index)
{
    auto board=UBApplication::boardController;auto doc=board->selectedDocument();
    if(!doc||index<0||index>=doc->pageCount()||index==board->activeSceneIndex())return;
    board->persistViewPositionOnCurrentScene();board->persistCurrentScene();board->setActiveDocumentScene(index);
}
void UBPaperInk::refreshPages()
{
    if(mClosing)return;
    auto board=UBApplication::boardController;auto doc=board->selectedDocument();if(!doc)return;
    mPageCount->setText(QString("%1 / %2").arg(board->activeSceneIndex()+1).arg(doc->pageCount()));
    const QString id=doc->uuid().toString();const bool changed=mDocumentId!=id||mPageList->count()!=doc->pageCount();
    QSignalBlocker blocker(mPageList);
    if(changed){mPageList->clear();mDocumentId=id;for(int i=0;i<doc->pageCount();++i){auto item=new QListWidgetItem(QString::number(i+1),mPageList);item->setData(Qt::UserRole,i);item->setSizeHint(QSize(128,112));item->setIcon(pageIcon(UBThumbnailAdaptor::get(doc,i)));}}
    const int index=board->activeSceneIndex();if(index>=0&&index<mPageList->count()){
        if(mPageList->currentRow()!=index){mPageList->setCurrentRow(index);mPageList->scrollToItem(mPageList->currentItem());}
        if(mPages->isVisible() && UBInputActivity::instance()->isIdle())if(auto scene=board->activeScene();scene&&!scene->isInputDevicePressed()){
            QPixmap pix(236,164);pix.fill(scene->isDarkBackground()?QColor("#202020"):Qt::white);QPainter p(&pix);p.setRenderHint(QPainter::Antialiasing);const auto context=scene->renderingContext();scene->setRenderingContext(UBGraphicsScene::NonScreen);scene->render(&p,QRectF(0,0,236,164),scene->normalizedSceneRect());scene->setRenderingContext(context);p.end();mPageList->item(index)->setIcon(pageIcon(pix));
        }
    }
}
int UBPaperInk::optionsHeight() const
{
    // The canvas can receive its resize before the toolbar has its new geometry.
    return mToolbarArea && mHeader && mDrawingTools && mToolbarArea->isVisible() && mDrawingTools->isVisible()
        ? qMax(0, mToolbarArea->sizeHint().height() - mHeader->sizeHint().height()) : 0;
}

void UBPaperInk::sync()
{
    if(mClosing)return;
    const bool board=mWindow->boardToolBar->isVisible();const bool lesson=board&&mWindow->teachingTabs()->currentIndex()==0;
    mToolbarArea->setVisible(board);mDrawingTools->setVisible(lesson);
    for(auto palette:mWindow->findChildren<UBStylusPalette*>())if(lesson)palette->hide();
    if(lesson){UBApplication::boardController->paletteManager()->leftPalette()->hide();UBApplication::boardController->paletteManager()->rightPalette()->setVisible(mLibraryOpen);}
    if (!lesson)
        closeOptions();
    refreshPen();
    layoutPanels();
}
void UBPaperInk::scheduleLayout()
{
    if(mClosing)return;
    if(mScheduled)return;mScheduled=true;QTimer::singleShot(0,this,[this]{mScheduled=false;layoutPanels();});
}
void UBPaperInk::layoutPanels()
{
    if(mClosing)return;
    auto view=UBApplication::boardController->controlView();if(!view)return;
    const int rail = mPagesOpen && mDrawingTools->isVisible() && view->width() > 740 ? 158 : 0;
    view->setPaperInkMargins(rail);
    mPages->setGeometry(0, 0, rail, view->height());
    mPages->setVisible(rail > 0);
    mPages->raise();
    layoutDrawingTools();
}
void UBPaperInk::layoutDrawingTools()
{
    for (auto nav : mNavigationButtons) {
        if (nav->defaultAction() && nav->defaultAction()->objectName() == "paperGraphDesk")
            nav->setToolButtonStyle(mHeader->width() < 1000 ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    }
    auto layout = mDrawingTools->layout();
    const auto margins = layout->contentsMargins();
    int remaining = mDrawingTools->width() - margins.left() - margins.right();
    const auto settings = UBSettings::settings();
    const bool touch = settings->value("Teaching/TouchFriendly", false).toBool();
    const auto buttons = mDrawingTools->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly);
    int labelledWidth = qMax(0, int(buttons.size()) - 1) * layout->spacing();
    for (auto button : buttons)
        labelledWidth += button->property("paperLabelWidth").toInt();
    const bool labels = settings->value("Teaching/ToolLabels", true).toBool() && labelledWidth <= remaining;
    QList<QAction*> overflow;
    bool full = false;
    for (auto button : buttons) {
        button->setToolButtonStyle(labels ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly);
        button->setFixedSize(labels ? button->property("paperLabelWidth").toInt() : (touch ? 44 : 36),
                             labels ? button->property("paperLabelHeight").toInt() : (touch ? 44 : 36));
        full = full || remaining < button->width();
        button->setVisible(!full);
        if (full)
            overflow.append(button->menu()
                ? mWindow->findChild<QAction*>(button->property("paperSource").toString())
                : button->defaultAction());
        remaining -= button->width() + layout->spacing();
    }
    if (mOverflowMenu->actions() != overflow) {
        mOverflowMenu->clear();
        mOverflowMenu->addActions(overflow);
    }
    mOverflowMenu->menuAction()->setVisible(!overflow.isEmpty());
}
int UBPaperInk::optionsTool() const
{
    if(mOptionsAction=="actionSelector")return UBStylusTool::Selector;
    if(mOptionsAction=="actionMarker")return UBStylusTool::Marker;
    if(mOptionsAction=="actionEraser")return UBStylusTool::Eraser;
    if(mOptionsAction=="actionLine")return UBStylusTool::Line;
    return UBStylusTool::Pen;
}
void UBPaperInk::openOptions(const QString &action)
{
    if (mClosing || !mDrawingTools->isVisible())
        return;
    auto shape = mWindow->findChild<QToolBar*>("lessonShapeToolbar");
    auto cover = mWindow->findChild<QToolBar*>("lessonCoverToolbar");
    if (!shape->isHidden() || !cover->isHidden())
        return;
    mOptionsAction = action;
    refreshPen();
    mToolOptions->show();
}
void UBPaperInk::closeOptions()
{
    mOptionsAction.clear();
    if (mHoverTimer)
        mHoverTimer->stop();
    if (mToolOptions)
        mToolOptions->hide();
}
void UBPaperInk::selectOptionsTool()
{
    const QString id = mOptionsAction;
    auto dc = UBDrawingController::drawingController();
    if (dc->stylusTool() == optionsTool())
        return;
    if (id == "actionLine")
        dc->setLineTool(UBSettings::settings()->value("Teaching/DashedLines", false).toBool());
    else if (auto source = mWindow->findChild<QAction*>(id))
        source->trigger();
    openOptions(id);
}
bool UBPaperInk::routeTabletEvent(QWidget *receiver,QTabletEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
    const QPointF global=event->globalPosition();
#else
    const QPointF global=event->globalPosF();
#endif
    const auto type=event->type();
    // Popups are top-level widgets, outside the toolbar hierarchy.
    // Route every packet while a popup is open, including taps outside it.
    if(auto popup=QApplication::activePopupWidget()){
        event->accept();
        // Release before dispatch: an action or embedded control may enter a
        // modal event loop, whose tablet events belong to that dialog.
        if(type==QEvent::TabletRelease){mTabletUiGesture=false;mTabletTarget=nullptr;}
        if(type==QEvent::TabletPress){mTabletUiGesture=true;mTabletTarget=nullptr;}
        QWidget *hit=nullptr;
        for(auto candidate:QApplication::topLevelWidgets())if(candidate->isVisible()&&candidate->windowType()==Qt::Popup&&candidate->rect().contains(candidate->mapFromGlobal(global.toPoint()))){
            hit=candidate->childAt(candidate->mapFromGlobal(global.toPoint()));if(!hit)hit=candidate;if(candidate==popup)break;
        }
        if(!hit&&type==QEvent::TabletPress){
            while(auto active=QApplication::activePopupWidget()){active->close();if(QApplication::activePopupWidget()==active)break;}
        }else if(auto menu=qobject_cast<QMenu*>(hit)){
            auto action=menu->actionAt(menu->mapFromGlobal(global.toPoint()));
            menu->setActiveAction(action);
            if(type==QEvent::TabletPress){mTabletMenu=menu;mTabletMenuAction=action;}
            if(action&&action->isEnabled()&&action->menu()&&(type==QEvent::TabletPress||type==QEvent::TabletMove))
                action->menu()->popup(menu->mapToGlobal(menu->actionGeometry(action).topRight()));
            if(type==QEvent::TabletRelease){
                QPointer<QAction> chosen=mTabletMenu==menu&&mTabletMenuAction==action?action:nullptr;
                mTabletMenu=nullptr;mTabletMenuAction=nullptr;
                if(chosen&&chosen->isEnabled()&&!chosen->isSeparator()&&!chosen->menu()&&event->button()==Qt::LeftButton){
                    while(auto active=QApplication::activePopupWidget()){active->close();if(QApplication::activePopupWidget()==active)break;}
                    // Let Qt finish the native pen release before an action can
                    // enter another event loop (for example a colour dialog).
                    QTimer::singleShot(0,this,[chosen]{if(chosen)chosen->trigger();});
                }
            }
        }else if(hit){
            const auto mouseType=type==QEvent::TabletPress?QEvent::MouseButtonPress:type==QEvent::TabletRelease?QEvent::MouseButtonRelease:QEvent::MouseMove;
            QMouseEvent mouse(mouseType,hit->mapFromGlobal(global.toPoint()),global,event->button(),event->buttons(),event->modifiers());QApplication::sendEvent(hit,&mouse);
        }
        return true;
    }
    // Each press starts a new gesture. A popup may consume the previous release,
    // and hovering must never prevent the next tip-down from reaching a control.
    if(type==QEvent::TabletPress){
        mTabletDoubleClick=false;
        const QList<QWidget*> roots = {mToolbarArea, mPages};
        auto overlay=[&roots](QWidget *widget)->QWidget*{
            if(!widget)return nullptr;
            for(auto root:roots)if(root&&root->isVisible()&&(widget==root||root->isAncestorOf(widget)))return root;
            return nullptr;
        };
        QWidget *target=receiver;auto root=overlay(target);
        if(!root){target=QApplication::widgetAt(global.toPoint());root=overlay(target);}
        // Tablet drivers can address the canvas even over a child overlay.
        // Hit-test those controls directly instead of relying on native widgetAt.
        if(!root)for(auto candidate:roots)if(candidate&&candidate->isVisible()&&candidate->rect().contains(candidate->mapFromGlobal(global.toPoint()))){
            root=candidate;target=candidate->childAt(candidate->mapFromGlobal(global.toPoint()));if(!target)target=candidate;break;
        }
        if(root){
            root->setAttribute(Qt::WA_NoMousePropagation);
            mTabletTarget=target;mTabletUiGesture=true;mHoverTimer->stop();
        }else{mTabletUiGesture=false;mTabletTarget=nullptr;mLastTabletTap=nullptr;mTabletTapTimer.invalidate();}
    }
    // A stroke that started on the page stays a stroke when crossing controls.
    if(!mTabletUiGesture)return false;
    QPointer<QWidget> target=mTabletTarget;
    if(auto popup=QApplication::activePopupWidget();popup&&popup->rect().contains(popup->mapFromGlobal(global.toPoint())))
        target=popup->childAt(popup->mapFromGlobal(global.toPoint()))?popup->childAt(popup->mapFromGlobal(global.toPoint())):popup;
    auto mouseType=type==QEvent::TabletPress?QEvent::MouseButtonPress:type==QEvent::TabletRelease?QEvent::MouseButtonRelease:QEvent::MouseMove;
    const bool combined=target && target->property("paperSource").toString() == "actionLine";
    if(type==QEvent::TabletPress&&event->button()==Qt::LeftButton&&combined&&target==mLastTabletTap&&mTabletTapTimer.isValid()&&mTabletTapTimer.elapsed()<QApplication::doubleClickInterval()){
        mouseType=QEvent::MouseButtonDblClick;mTabletDoubleClick=true;mLastTabletTap=nullptr;mTabletTapTimer.invalidate();
    }
    if(type==QEvent::TabletRelease){
        if(!mTabletDoubleClick&&target&&event->button()==Qt::LeftButton&&target->rect().contains(target->mapFromGlobal(global.toPoint()))){mLastTabletTap=target;mTabletTapTimer.start();}
        else{mLastTabletTap=nullptr;mTabletTapTimer.invalidate();}
        mTabletUiGesture=false;mTabletTarget=nullptr;
    }
    if((type==QEvent::TabletPress||type==QEvent::TabletRelease)&&event->button()==Qt::LeftButton){
        if(auto button=qobject_cast<QToolButton*>(target.data());button&&button->menu()&&button->popupMode()==QToolButton::InstantPopup){
            // Finish the entire tip gesture before opening a native popup. Qt
            // 6.8 can forward the opener's release into the popup and return
            // without updating its tablet-button state; the next tap then
            // arrives as movement rather than a press.
            event->accept();
            if(type==QEvent::TabletPress){mTabletMenu=nullptr;mTabletMenuAction=nullptr;}
            else if(button->rect().contains(button->mapFromGlobal(global.toPoint()))){
                QPointer<QToolButton> anchor=button;QPointer<QMenu> menu=button->menu();
                QTimer::singleShot(0,this,[this,anchor,menu]{
                    if(!mClosing&&anchor&&anchor->isVisible()&&menu)menu->popup(anchor->mapToGlobal(QPoint(0,anchor->height())));
                });
            }
            return true;
        }
    }
    // Accept the tablet packet so Qt does not also synthesize a second click.
    // The normal widget mouse handlers retain click, drag and popup semantics.
    event->accept();
    if(target){QMouseEvent mouse(mouseType,target->mapFromGlobal(global.toPoint()),global,event->button(),event->buttons(),event->modifiers());QApplication::sendEvent(target,&mouse);}
    return true;
}

// Pan directly so the drawing controller, colour, selection and options stay intact.
bool UBPaperInk::handleSpacePan(QObject *object, QEvent *event)
{
    auto board = UBApplication::boardController;
    auto view = board->controlView();
    if (!view) return false;
    auto canvas = view->viewport();
    const auto type = event->type();
    if ((mSpaceHeld || mPanning) && (type == QEvent::ApplicationDeactivate
        || (type == QEvent::WindowDeactivate && object == mWindow)
        || (type == QEvent::Hide && (object == canvas || object == view))
        || (type == QEvent::FocusOut && object == view))) {
        mSpaceHeld = mPanning = false;
        canvas->setCursor(mSavedCursor);
        return false;
    }
    if (type == QEvent::KeyPress || type == QEvent::KeyRelease || type == QEvent::ShortcutOverride) {
        auto key = static_cast<QKeyEvent*>(event);
        if (key->key() != Qt::Key_Space) return false;
        if (type == QEvent::KeyRelease) {
            if (!mSpaceHeld) return false;
            if (!key->isAutoRepeat()) {
                mSpaceHeld = false;
                if (!mPanning) canvas->setCursor(mSavedCursor);
            }
            key->accept();
            return true;
        }
        if (!mSpaceHeld) {
            if (key->modifiers() != Qt::NoModifier || !mDrawingTools->isVisible()
                || (object != view && object != canvas && object != mWindow)
                || QApplication::activeModalWidget() || QApplication::activePopupWidget()
                || view->pointerDown()) return false;
            auto scene = board->activeScene();
            if (!scene) return false;
            auto focus = scene->focusItem();
            if (focus && (focus->flags().testFlag(QGraphicsItem::ItemAcceptsInputMethod)
                || dynamic_cast<QGraphicsTextItem*>(focus) || dynamic_cast<QGraphicsProxyWidget*>(focus)))
                return false;
            if (type == QEvent::KeyPress && !key->isAutoRepeat()) {
                if (!mPanning) mSavedCursor = canvas->cursor();
                mSpaceHeld = true;
                if (!mPanning) canvas->setCursor(Qt::OpenHandCursor);
            }
        }
        key->accept();
        return true;
    }
    if ((!mSpaceHeld && !mPanning) || object != canvas) return false;
    const bool press = type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick || type == QEvent::TabletPress;
    const bool release = type == QEvent::MouseButtonRelease || type == QEvent::TabletRelease;
    if (!press && !release && type != QEvent::MouseMove && type != QEvent::TabletMove) return false;
    auto pointer = static_cast<QSinglePointEvent*>(event);
    if (press && pointer->button() == Qt::LeftButton) {
        mPanning = true;
        mPanPoint = pointer->position();
        canvas->setCursor(Qt::ClosedHandCursor);
    } else if (release && pointer->button() == Qt::LeftButton) {
        mPanning = false;
        canvas->setCursor(mSpaceHeld ? QCursor(Qt::OpenHandCursor) : mSavedCursor);
    } else if (mPanning && !press && !release) {
        const auto delta = pointer->position() - mPanPoint;
        mPanPoint = pointer->position();
        board->handScroll(delta.x(), delta.y());
    }
    event->accept();
    return true;
}

bool UBPaperInk::eventFilter(QObject *object,QEvent *event)
{
    if(mClosing)return false;
    if ((mSpaceHeld || mPanning || event->type() == QEvent::ShortcutOverride
         || event->type() == QEvent::KeyPress) && handleSpacePan(object,event)) return true;
    auto view=UBApplication::boardController->controlView();
    auto widget=qobject_cast<QWidget*>(object);
    if(widget&&(event->type()==QEvent::TabletPress||event->type()==QEvent::TabletMove||event->type()==QEvent::TabletRelease))
        if(routeTabletEvent(widget,static_cast<QTabletEvent*>(event)))return true;
    if(event->type()==QEvent::TabletLeaveProximity){
        if(auto button=qobject_cast<QAbstractButton*>(mTabletTarget.data()))button->setDown(false);
        mTabletUiGesture=false;mTabletTarget=nullptr;mLastTabletTap=nullptr;mTabletTapTimer.invalidate();
    }
    auto tool=qobject_cast<QToolButton*>(object);
    if(tool&&tool->property("paperOptions").toBool()){
        if(event->type()==QEvent::Enter){
            if(UBSettings::settings()->value("Teaching/PenTrayHover",false).toBool()){mHoverAnchor=tool;mHoverTimer->start();}
            else {mHoverTimer->stop();mHoverAnchor=nullptr;}
        }
        else if(event->type()==QEvent::Leave){mHoverTimer->stop();}
        else if(event->type()==QEvent::MouseButtonDblClick&&tool->property("paperSource").toString()=="actionLine"){
            auto e=static_cast<QMouseEvent*>(event);if(e->button()==Qt::LeftButton){
                mWindow->findChild<QAction*>(UBSettings::settings()->value("Teaching/DashedLines",false).toBool()?"actionLine":"actionTeachingDash")->trigger();
                tool->setDown(false);tool->setProperty("paperIgnoreRelease",true);openOptions(tool->property("paperSource").toString());return true;
            }
        }else if(event->type()==QEvent::MouseButtonRelease&&tool->property("paperIgnoreRelease").toBool()){
            tool->setProperty("paperIgnoreRelease",false);tool->setDown(false);return true;
        }
    }
    if(event->type()==QEvent::KeyPress&&static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape){
        closeOptions();if(auto scene=UBApplication::boardController->activeScene())scene->cancelCircleErase();
    }
    // Keep the canvas geometry stable while a stroke is in progress.
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TabletPress || event->type() == QEvent::TouchBegin)
        mHoverTimer->stop();
    if(event->type()==QEvent::Show&&(qobject_cast<UBStylusPalette*>(object)||object==UBApplication::boardController->paletteManager()->leftPalette()||(!mLibraryOpen&&object==UBApplication::boardController->paletteManager()->rightPalette()))&&mWindow->boardToolBar->isVisible()){
        QPointer<QWidget> palette=qobject_cast<QWidget*>(object);QTimer::singleShot(0,this,[palette]{if(palette)palette->hide();});
    }
    if ((object == view || object == mDrawingTools)
        && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        scheduleLayout();
    if (event->type() == QEvent::Show && (object->objectName() == "lessonShapeToolbar"
                                        || object->objectName() == "lessonCoverToolbar"))
        closeOptions();
    return false;
}
