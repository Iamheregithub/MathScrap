// SPDX-License-Identifier: GPL-3.0-only
#include "UBTeachingTools.h"
#include "domain/UBShapeGeometry.h"
#include "UBPaperInk.h"
#include "UBLessonTools.h"
#include <QtWidgets>
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebChannel>
#include <QPrinter>
#include <QPrintDialog>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDomDocument>
#include "domain/UBGraphicsItemDelegate.h"
#include "gui/UBMainWindow.h"
#include "gui/UBStylusPalette.h"
#include "core/UBApplication.h"
#include "core/UBApplicationController.h"
#include "core/UBSettings.h"
#include "core/UBShortcutManager.h"
#include "board/UBBoardController.h"
#include "board/UBBoardView.h"
#include "board/UBBoardPaletteManager.h"
#include "board/UBDrawingController.h"
#include "domain/UBGraphicsScene.h"
#include "domain/UBGraphicsSvgItem.h"
#include "domain/UBGraphicsWidgetItem.h"
#include "domain/UBQuadraticFormula.h"
#include "domain/UBMathFormula.h"

UBTeachingTools::UBTeachingTools(UBMainWindow *window) : QObject(window), mWindow(window)
{
    auto toolbar = window->boardToolBar;
    auto add = [this, toolbar](const QString &id, const QString &text, const QString &icon) {
        auto action = new QAction(QIcon(icon), text, mWindow);
        action->setObjectName(id);
        action->setToolTip(text);
        toolbar->insertAction(mWindow->actionBoard, action);
        mWindow->addAction(action);
        return action;
    };
    auto dash = add("actionTeachingDash", tr("Dashed Line"), ":/images/teaching/dash.svg");
    dash->setCheckable(true);
    dash->setAutoRepeat(false);
    dash->setShortcut(QKeySequence("Ctrl+Shift+L"));
    dash->setProperty("ungrouped", true);
    window->actionLine->setText(tr("Solid Line"));
    window->actionLine->setToolTip(tr("Draw a solid straight line"));
    auto syncLineChoices = [window, dash] {
        const bool line = UBDrawingController::drawingController()->stylusTool() == UBStylusTool::Line;
        const bool dashed = UBSettings::settings()->value("Teaching/DashedLines", false).toBool();
        dash->setChecked(line && dashed);
        window->actionLine->setChecked(line && !dashed);
    };
    connect(dash, &QAction::triggered, this, [syncLineChoices] {
        UBDrawingController::drawingController()->setLineTool(true);
        syncLineChoices();
    });
    connect(window->actionLine, &QAction::triggered, this, [syncLineChoices] {
        UBDrawingController::drawingController()->setLineTool(false);
        syncLineChoices();
    });
    connect(UBDrawingController::drawingController(), &UBDrawingController::stylusToolChanged, this,
            [syncLineChoices](int, int) { syncLineChoices(); });
    syncLineChoices();
    auto shapes = add("actionTeachingShapes", tr("Shapes"), ":/images/teaching/shapes.svg");
    mShapes = shapes;
    shapes->setCheckable(true);
    shapes->setProperty("ungrouped", true);
    connect(shapes, &QAction::triggered, this, &UBTeachingTools::shapeDialog);
    auto graph = add("actionTeachingGraphDesk", tr("GraphDesk"), ":/images/teaching/graph.svg");
    connect(graph, &QAction::triggered, this, &UBTeachingTools::openGraphDesk);
    auto insertFormula=[this](const QString &kind){
        if(UBApplication::applicationController->displayMode()!=UBApplicationController::Board)UBApplication::applicationController->showBoard();
        mWindow->teachingTabs()->setCurrentIndex(0);auto board=UBApplication::boardController;auto scene=board->activeScene();if(!scene)return;
        UBMathFormula::State state;state.kind=kind;
        auto item=scene->addSvg(QUrl(),board->controlView()->mapToScene(board->controlView()->viewport()->rect().center()),UBMathFormula::render(state));
        item->fitFormulaInView();mWindow->actionSelector->trigger();scene->clearSelection();item->setSelected(true);scene->updateSelectionFrame();
        if(auto inputs=item->formulaInputWidget())if(auto field=inputs->findChild<QLineEdit*>("formulaValue0"))field->setFocus();
    };
    auto quadratic=add("actionTeachingQuadratic",tr("Quadratic formula"),":/images/teaching/functions.svg");
    connect(quadratic,&QAction::triggered,this,[insertFormula]{insertFormula("quadratic");});
    auto functions=add("actionTeachingFunctions",tr("Functions"),":/images/teaching/functions.svg");
    auto formulaMenu=new QMenu(mWindow);formulaMenu->setObjectName("mathscrapFunctionsMenu");functions->setMenu(formulaMenu);
    functions->setCheckable(true);functions->setProperty("ungrouped",true);
    connect(formulaMenu,&QMenu::aboutToShow,this,[this,functions]{
        mWindow->actionSelector->trigger();
        if(auto cover=mWindow->findChild<QAction*>("actionLessonCover");cover&&cover->isChecked())cover->trigger();
        functions->setChecked(true);
    });
    connect(formulaMenu,&QMenu::aboutToHide,this,[functions]{functions->setChecked(false);});
    auto calculator=formulaMenu->addAction(tr("Function Calculator"));
    calculator->setObjectName("insertFunctionCalculator");
    connect(calculator,&QAction::triggered,this,[this]{
        if(UBApplication::applicationController->displayMode()!=UBApplicationController::Board)
            UBApplication::applicationController->showBoard();
        mWindow->teachingTabs()->setCurrentIndex(0);
        auto board=UBApplication::boardController;auto scene=board->activeScene();if(!scene)return;
        // Stop shape placement explicitly, including when Selector was already
        // active: re-triggering Selector alone does not emit a tool change.
        cancelShapeDrag();mShapeDrawing=false;
        if(mShapeBar)mShapeBar->hide();mShapes->setChecked(false);
        if(auto cover=mWindow->findChild<QAction*>("actionLessonCover");cover&&cover->isChecked())cover->trigger();
        board->controlView()->viewport()->unsetCursor();
        const QString path=UBSettings::settings()->applicationApplicationsLibraryDirectory()+"/FunctionCalculator.wgt";
        if(!QFileInfo::exists(path+"/index.html")){
            QMessageBox::warning(mWindow,tr("Function Calculator"),tr("The Function Calculator files are missing. Reinstall the complete MathScrap package."));return;
        }
        auto view=board->controlView();
        const QPointF centre=view->mapToScene(view->viewport()->rect().center());
        auto item=board->addW3cWidget(QUrl::fromLocalFile(path),centre);if(!item)return;
        item->setTransform(QTransform()); // fit once, independent of import DPI scaling
        // Widget uses the existing proportion-preserving delegate and document
        // preference persistence. No temporary browser page or remote service.
        const qreal scale=qMin(qreal(1),qMin(view->viewport()->width()*.85/(680*view->transform().m11()),
                                                        view->viewport()->height()*.80/(660*view->transform().m22())));
        item->setScale(scale);item->setPos(centre-QPointF(340,330)*scale);
        mWindow->actionSelector->trigger();scene->clearSelection();item->setSelected(true);scene->updateSelectionFrame();item->setFocus();
    });
    formulaMenu->addSeparator();
    for(const auto &kind:UBMathFormula::kinds()){
        if(kind=="pythagoras"||kind=="quotient")formulaMenu->addSeparator();
        auto choice=formulaMenu->addAction(UBMathFormula::title(kind));choice->setObjectName("insertFormula-"+kind);
        connect(choice,&QAction::triggered,this,[insertFormula,kind]{insertFormula(kind);});
    }
    auto zoomIn = add("actionTeachingZoomIn", tr("Zoom +"), ":/images/stylusPalette/zoomIn.png");
    auto zoomOut = add("actionTeachingZoomOut", tr("Zoom −"), ":/images/stylusPalette/zoomOut.png");
    auto reset = add("actionTeachingZoomReset", tr("Reset zoom"), ":/images/stylusPalette/zoomOut.png");
    zoomIn->setShortcut(QKeySequence("Ctrl++"));
    zoomOut->setShortcut(QKeySequence("Ctrl+-"));
    reset->setShortcut(QKeySequence("Ctrl+0"));
    connect(zoomIn, &QAction::triggered, this, [] { UBApplication::boardController->zoomIn(); });
    connect(zoomOut, &QAction::triggered, this, [] { UBApplication::boardController->zoomOut(); });
    connect(reset, &QAction::triggered, this, [] { UBApplication::boardController->zoomRestore(); });
    UBShortcutManager::shortcutManager()->addActions(tr("Teaching"), {dash, shapes, graph, functions, quadratic, zoomIn, zoomOut, reset}, window);

    new UBLessonTools(window);

    // Keep real actions registered and visible for shortcuts. Only toolbar
    // presentation proxies are hidden; this also preserves disabled states.
    int group = 0;
    for (auto source : toolbar->actions()) {
        if (source->isSeparator()) {
            // Fixed upstream group dividers have no position in a user-ordered
            // toolbar. Leaving them in place gathers all five before Stylus.
            toolbar->removeAction(source);
            continue;
        }
        // Keep numbering stable for existing saved toolbar preferences, but
        // never expose the expansion spacer as an unnamed classroom control.
        if (source->objectName().isEmpty()) source->setObjectName(QString("teachingGroup%1").arg(group++));
        if (auto widgetAction = qobject_cast<QWidgetAction*>(source)) {
            auto widget = widgetAction->defaultWidget();
            if (widget && widget->property("teachingLabel").toString().isEmpty()
                && widget->sizePolicy().horizontalPolicy() == QSizePolicy::MinimumExpanding) {
                toolbar->removeAction(source);
                continue;
            }
        }
        const QString id = source->objectName();
        mDefaultTop << id;
        mTop[id] = source;
        if (qobject_cast<QWidgetAction*>(source)) continue;
        mWindow->addAction(source);
        auto proxy = new QAction(this);
        proxy->setMenu(source->menu());
        auto sync = [source, proxy] {
            proxy->setText(source->text());
            proxy->setIcon(source->icon());
            proxy->setToolTip(source->toolTip());
            proxy->setEnabled(source->isEnabled());
            proxy->setCheckable(source->isCheckable());
            proxy->setChecked(source->isChecked());
            proxy->setVisible(source->isVisible() && !source->property("teachingHiddenTop").toBool());
        };
        connect(source, &QAction::changed, proxy, sync);
        connect(proxy, &QAction::triggered, source, [source] { source->trigger(); });
        sync();
        QAction *presentation = proxy;
        // These native buttons carry menus or press/long-press behaviour on
        // the widget itself. Keep a stable owned widget when changing order.
        if (source == window->actionMenu || source == window->actionPages || source == window->actionErase) {
            auto oldButton = qobject_cast<QToolButton*>(toolbar->widgetForAction(source));
            auto button = new QToolButton;
            button->setObjectName("teaching-" + id);
            if (oldButton && !oldButton->objectName().isEmpty())
                button->setObjectName(oldButton->objectName());
            button->setDefaultAction(proxy);
            button->setAutoRaise(true);
            button->setIconSize(toolbar->iconSize());
            button->setToolButtonStyle(toolbar->toolButtonStyle());
            connect(toolbar, &QToolBar::iconSizeChanged, button, &QToolButton::setIconSize);
            connect(toolbar, &QToolBar::toolButtonStyleChanged, button, &QToolButton::setToolButtonStyle);
            if (oldButton && oldButton->menu()) {
                button->setMenu(oldButton->menu());
                button->setPopupMode(oldButton->popupMode());
            }
            auto palette = UBApplication::boardController->paletteManager();
            if (source == window->actionPages) {
                connect(button, SIGNAL(pressed()), palette, SLOT(pagePaletteButtonPressed()));
                connect(button, SIGNAL(released()), palette, SLOT(pagePaletteButtonReleased()));
            } else if (source == window->actionErase) {
                connect(button, SIGNAL(pressed()), palette, SLOT(erasePaletteButtonPressed()));
                connect(button, SIGNAL(released()), palette, SLOT(erasePaletteButtonReleased()));
            }
            auto wrapper = new QWidgetAction(this);
            wrapper->setObjectName("teaching-presentation-" + id);
            wrapper->setDefaultWidget(button);
            wrapper->setMenu(button->menu());
            wrapper->setText(source->text());
            wrapper->setIcon(source->icon());
            wrapper->setEnabled(source->isEnabled());
            connect(wrapper, &QAction::triggered, button, &QToolButton::click);
            connect(source, &QAction::changed, wrapper, [source, wrapper] {
                wrapper->setVisible(source->isVisible() && !source->property("teachingHiddenTop").toBool());
                wrapper->setText(source->text());
                wrapper->setIcon(source->icon());
                wrapper->setEnabled(source->isEnabled());
            });
            presentation = wrapper;
        }
        toolbar->insertAction(source, presentation);
        toolbar->removeAction(source);
        mProxies[source] = presentation;
    }
    const QList<QAction*> tools = {window->actionPen, window->actionEraser, window->actionMarker,
        window->actionSelector, window->actionPlay, window->actionHand, window->actionZoomIn,
        window->actionZoomOut, window->actionLine, dash, window->actionText,
        window->actionCapture, window->actionVirtualKeyboard, window->actionSnap, shapes, functions, window->findChild<QAction*>("actionLessonCover")};
    for (auto action : tools) {
        mBottom[action->objectName()] = action;
        mDefaultBottom << action->objectName();
        action->setAutoRepeat(false);
    }
    window->findChild<QAction*>("actionLessonCover")->setProperty("ungrouped",true);
    const QStringList paperOrder={"actionSelector","actionPen","actionMarker","actionEraser","actionLine","actionTeachingShapes","actionLessonCover","actionText","actionTeachingFunctions"};
    const auto remaining=mDefaultBottom;mDefaultBottom=paperOrder;for(const auto &id:remaining)if(!mDefaultBottom.contains(id))mDefaultBottom<<id;
    mDefaultBottom.removeAll("actionTeachingDash");
    auto customizeAction = mCustomize = new QAction(tr("Customize workspace…"), this);
    customizeAction->setToolTip(tr("Choose visible tools and drag to change their order"));
    customizeAction->setObjectName("actionTeachingCustomize");
    for (auto menu : window->findChildren<QMenu*>())
        if (menu->actions().contains(window->actionPreferences))
            menu->insertAction(window->actionPreferences, customizeAction);
    connect(customizeAction, &QAction::triggered, this, &UBTeachingTools::customize);
    toolbar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(toolbar, &QWidget::customContextMenuRequested, this, [this] { customize(); });
    createShapeToolbar();
    // Context tools reuse the board's selection engine, but own the visible
    // active-tool state. Apply this to the real actions so every toolbar agrees.
    auto syncSelector=[this]{
        bool context=false;
        for(const auto &id:{"actionTeachingShapes","actionLessonCover","actionTeachingFunctions"})
            if(auto action=mWindow->findChild<QAction*>(id))context |= action->isChecked();
        if(UBDrawingController::drawingController()->stylusTool()==UBStylusTool::Selector)
            mWindow->actionSelector->setChecked(!context);
    };
    for(const auto &id:{"actionTeachingShapes","actionLessonCover","actionTeachingFunctions"})
        if(auto action=mWindow->findChild<QAction*>(id))connect(action,&QAction::toggled,this,[syncSelector](bool){syncSelector();});
    if(auto lesson=mWindow->findChild<UBLessonTools*>())lesson->applyTouchMode();
    qApp->installEventFilter(this);
    applyLayout();
    auto paper=new UBPaperInk(mWindow);
    auto eraseAll = mWindow->findChild<QAction*>("actionPaperEraseAll");
    mBottom.insert(eraseAll->objectName(), eraseAll);
    mDefaultBottom.insert(mDefaultBottom.indexOf("actionEraser") + 1, eraseAll->objectName());
    // Toolbar tablet routing goes first, then on-cover controls, then shape
    // drawing. A full-page shade must never swallow taps on the pen toolbar.
    if(auto lesson=mWindow->findChild<UBLessonTools*>()){qApp->removeEventFilter(lesson);qApp->installEventFilter(lesson);}
    qApp->removeEventFilter(paper);qApp->installEventFilter(paper);
}

bool UBTeachingTools::eventFilter(QObject *watched, QEvent *event)
{
    auto board = UBApplication::boardController;
    if (!board) return false;
    if ((watched == mWindow && event->type() == QEvent::Resize)
        || (watched == mShapeBar && event->type() == QEvent::Show))
        layoutShapeToolbar();
    if (watched == mShapeBar && event->type() == QEvent::StyleChange)
        QTimer::singleShot(0, this, &UBTeachingTools::layoutShapeToolbar);
    auto view = mShapeDrawing ? board->controlView() : nullptr;
    if (mShapeDrawing && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        finishShapeTool(); mWindow->actionSelector->trigger(); return true;
    }
    if (mShapeDrawing && (watched == view->viewport() || (watched == view && (event->type()==QEvent::TabletPress || event->type()==QEvent::TabletMove || event->type()==QEvent::TabletRelease))) && mWindow->teachingTabs()->currentIndex() == 0) {
        const auto type = event->type();
        const bool tablet = type == QEvent::TabletPress || type == QEvent::TabletMove || type == QEvent::TabletRelease;
        const bool mouse = type == QEvent::MouseButtonPress || type == QEvent::MouseMove || type == QEvent::MouseButtonRelease;
        if (tablet || mouse) {
            QPointF position;
            Qt::KeyboardModifiers modifiers;
            bool press = type == QEvent::TabletPress || type == QEvent::MouseButtonPress;
            bool release = type == QEvent::TabletRelease || type == QEvent::MouseButtonRelease;
            if (tablet) {
                auto e = static_cast<QTabletEvent*>(event);
                modifiers=e->modifiers();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                position = e->position();
#else
                position = e->posF();
#endif
            } else {
                auto e = static_cast<QMouseEvent*>(event);
                modifiers=e->modifiers();
                if ((press || release) && e->button() != Qt::LeftButton) return false;
                position = e->pos();
            }
            auto scene = board->activeScene();
            if (!scene) return false;
            const auto point = view->mapToScene(position.toPoint());
            if (press) {
                cancelShapeDrag(); mShapeTarget.clear(); scene->clearSelection();
                mShapeScene = scene.get(); mShapeStart = point; mShapeDragging = true;
                mShapePreview = new QGraphicsPathItem;
                auto face=new QGraphicsPathItem(mShapePreview);face->setData(0,"face");face->setZValue(-1);
                auto hidden=new QGraphicsPathItem(mShapePreview);hidden->setData(0,"hidden");
                mShapePreview->setZValue(1900000);
                // Transient previews are owned here, outside OpenBoard's
                // deferred document-item deletion registry and item counts.
                scene->QGraphicsScene::addItem(mShapePreview);
            }
            if (mShapeDragging && mShapeScene == scene.get()) {
                const QRectF rect=UBShapeGeometry::drawRect(mShapeStart,point,mShapeType,mPolygonSides->value(),modifiers);
                const auto paths=UBShapeGeometry::paths(mShapeType,rect,mPolygonSides->value());
                mShapePreview->setPath(paths.visible+paths.marker);
                QPen pen(mShapeBorder,mShapeWidth->currentData().toDouble());
                pen.setJoinStyle(Qt::RoundJoin);
                mShapePreview->setPen(pen);
                mShapePreview->setBrush(Qt::NoBrush);
                for(auto child:mShapePreview->childItems())if(auto path=dynamic_cast<QGraphicsPathItem*>(child)) {
                    if(child->data(0)=="face"){path->setPath(paths.face);path->setPen(Qt::NoPen);path->setBrush(mNoFill?QBrush(Qt::NoBrush):QBrush(mShapeFill));}
                    else {path->setPath(paths.hidden);auto dash=pen;dash.setDashPattern({4,3});path->setPen(dash);path->setBrush(Qt::NoBrush);}
                }
                if (release) {
                    const auto svg = shapeSvg(rect);
                    cancelShapeDrag();
                    if (rect.width() >= 3 && rect.height() >= 3) {
                        auto item = scene->addSvg(QUrl(), rect.center(), svg);
                        // addSvg centres and scales imported SVGs; drawn geometry
                        // uses exact page dimensions and placement instead.
                        if (!item) { mShapeDrawing=false;view->viewport()->unsetCursor();return true; }
                        item->setScale(1); item->setTransform(QTransform());
                        item->setPos(rect.topLeft() - QPointF(12,12));
                        mShapeDrawing = false; view->viewport()->unsetCursor();
                        finishShapeTool(); mWindow->actionSelector->trigger(); scene->clearSelection(); item->setSelected(true); scene->updateSelectionFrame();
                    }
                }
            }
            event->accept(); return true;
        }
    }
    if (event->type() != QEvent::ShortcutOverride) return false;
    auto key = static_cast<QKeyEvent*>(event);
    if (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    bool editing = false;
    for (auto widget = QApplication::focusWidget(); widget; widget = widget->parentWidget()) {
        editing |= qobject_cast<QLineEdit*>(widget) || qobject_cast<QTextEdit*>(widget)
                || qobject_cast<QPlainTextEdit*>(widget) || qobject_cast<QAbstractSpinBox*>(widget)
                || qobject_cast<QWebEngineView*>(widget);
        if (auto view = qobject_cast<QGraphicsView*>(widget))
            editing |= view->scene() && dynamic_cast<QGraphicsTextItem*>(view->scene()->focusItem());
    }
    if (editing) { key->accept(); return true; }
    return false;
}

void UBTeachingTools::applyLayout()
{
    auto settings = UBSettings::settings();
    QStringList topOrder = settings->value("Teaching/TopOrder", mDefaultTop).toStringList();
    for (auto id : mDefaultTop) if (!topOrder.contains(id)) topOrder << id;
    for (auto id : topOrder) {
        auto source = mTop.value(id);
        if (!source) continue;
        const bool show = settings->value("Teaching/Top/" + id, true).toBool();
        source->setProperty("teachingHiddenTop", !show);
        auto display = mProxies.value(source, source);
        // Moving QWidgetActions via removeAction can delete their widgets.
        mWindow->boardToolBar->addAction(display);
        if (!mProxies.contains(source)) display->setVisible(show);
        if (mProxies.contains(source))
            display->setVisible(show && source->isVisible());
    }
    for (auto source : mBottom) {
        const bool show = settings->value("Teaching/Bottom/" + source->objectName(),
                                         source != mWindow->actionPointer).toBool();
        source->setProperty("teachingHiddenBottom", !show);
    }
    QStringList bottomOrder = settings->value("Teaching/BottomOrder", mDefaultBottom).toStringList();
    for (auto palette : mWindow->findChildren<UBStylusPalette*>())
        palette->applyTeachingLayout(bottomOrder);
    if(auto paper=mWindow->findChild<UBPaperInk*>())paper->rebuild();
}

void UBTeachingTools::customize()
{
    const bool wasMaximized=mWindow->isMaximized();
    auto settings=UBSettings::settings();
    QDialog dialog(mWindow);dialog.setObjectName("customizeWorkspace");dialog.setWindowTitle(tr("Customize workspace"));
    dialog.resize(820,660);dialog.setMinimumSize(620,560);
    auto layout=new QVBoxLayout(&dialog);layout->setContentsMargins(22,20,22,18);layout->setSpacing(12);
    auto heading=new QLabel(tr("Customize toolbar"));heading->setStyleSheet("font-size:21px;font-weight:600;");layout->addWidget(heading);
    auto tabs=new QTabWidget(&dialog);tabs->setObjectName("workspaceTabs");layout->addWidget(tabs,1);
    auto tools=new QWidget;auto toolLayout=new QVBoxLayout(tools);toolLayout->setSpacing(12);tabs->addTab(tools,tr("Tools"));
    auto hint=new QLabel(tr("Drag tools left or right. Select several to move them together. Add optional tools below, or remove tools you do not use. Their keyboard shortcuts remain available."));hint->setWordWrap(true);toolLayout->addWidget(hint);
    auto previewRow=new QHBoxLayout;
    auto preview=new QListWidget;preview->setObjectName("workspaceToolbarPreview");
    preview->setViewMode(QListView::IconMode);preview->setFlow(QListView::LeftToRight);preview->setWrapping(false);
    preview->setMovement(QListView::Snap);preview->setDragDropMode(QAbstractItemView::InternalMove);preview->setDefaultDropAction(Qt::MoveAction);
    preview->setSelectionMode(QAbstractItemView::ExtendedSelection);preview->setIconSize(QSize(28,28));preview->setGridSize(QSize(96,82));preview->setFixedHeight(112);preview->setSpacing(2);
    previewRow->addWidget(preview,1);toolLayout->addLayout(previewRow);
    auto controls=new QHBoxLayout;auto left=new QPushButton(tr("Move left"));left->setObjectName("workspaceMoveLeft");auto right=new QPushButton(tr("Move right"));auto remove=new QPushButton(tr("Remove from toolbar"));remove->setObjectName("workspaceRemove");
    controls->addWidget(left);controls->addWidget(right);controls->addStretch();controls->addWidget(remove);toolLayout->addLayout(controls);
    auto availableTitle=new QLabel(tr("Available tools"));availableTitle->setStyleSheet("font-size:16px;font-weight:600;");toolLayout->addWidget(availableTitle);
    auto search=new QLineEdit;search->setPlaceholderText(tr("Find a tool…"));search->setClearButtonEnabled(true);toolLayout->addWidget(search);
    auto available=new QListWidget;available->setObjectName("workspaceAvailableTools");available->setSelectionMode(QAbstractItemView::ExtendedSelection);available->setIconSize(QSize(26,26));available->setSpacing(4);toolLayout->addWidget(available,1);
    auto add=new QPushButton(tr("Add to toolbar"));add->setObjectName("workspaceAdd");toolLayout->addWidget(add,0,Qt::AlignRight);
    auto note=new QLabel(tr("Line: double-click to switch solid / dashed. Zoom In and Zoom Out can be added separately. Erase All has its own button beside Eraser."));note->setWordWrap(true);toolLayout->addWidget(note);
    auto covers=new QWidget;covers->setObjectName("workspaceCoverControls");auto coversLayout=new QVBoxLayout(covers);tabs->addTab(covers,tr("Covers"));
    auto coverHint=new QLabel(tr("Choose the default cover colour. Select a cover first to change its colour too."));coverHint->setWordWrap(true);coversLayout->addWidget(coverHint);
    for(const auto &id:{"lessonCoverColour"}){
        if(auto action=mWindow->findChild<QAction*>(id)){
            auto button=new QToolButton(covers);button->setDefaultAction(action);button->setToolButtonStyle(Qt::ToolButtonTextOnly);button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);coversLayout->addWidget(button);
        }
    }
    coversLayout->addStretch();
    auto appearance=new QWidget;auto appearanceLayout=new QVBoxLayout(appearance);appearanceLayout->setSpacing(18);tabs->addTab(appearance,tr("Layout && appearance"));
    auto touch=new QCheckBox(tr("Touch-friendly controls — larger buttons and shade handles"));touch->setObjectName("lessonTouchFriendly");touch->setChecked(settings->value("Teaching/TouchFriendly",false).toBool());appearanceLayout->addWidget(touch);
    auto labels=new QCheckBox(tr("Show drawing tool names"));labels->setObjectName("workspaceToolLabels");labels->setChecked(settings->value("Teaching/ToolLabels",true).toBool());appearanceLayout->addWidget(labels);
    auto hover=new QCheckBox(tr("Show drawing tool options on hover"));hover->setObjectName("workspacePenTrayHover");hover->setChecked(settings->value("Teaching/PenTrayHover",false).toBool());hover->setToolTip(tr("Show colour, thickness, or eraser size when the pointer rests over a drawing tool. Click or tap the tool to open or close its options."));appearanceLayout->addWidget(hover);
    auto pages=new QCheckBox(tr("Show the Pages sidebar"));pages->setObjectName("workspacePages");pages->setChecked(settings->value("Teaching/PaperInkPages",true).toBool());appearanceLayout->addWidget(pages);
    auto explanation=new QLabel(tr("The top navigation keeps Documents, Lesson, GraphDesk, undo and page controls within reach. Settings & more is available from the cog in the top toolbar. Right-click the drawing tools to customize their order and visibility."));explanation->setWordWrap(true);appearanceLayout->addWidget(explanation);appearanceLayout->addStretch();
    dialog.setStyleSheet("QDialog{background:#f7f3e9;color:#263c3b;} QTabWidget::pane{border:1px solid #ddd7cb;border-radius:8px;background:#fffdf7;} QTabBar::tab{padding:10px 18px;background:#eee9de;color:#263c3b;} QTabBar::tab:selected{background:#dceae4;} QListWidget{background:#fffdf7;border:1px solid #d8d2c5;border-radius:10px;padding:5px;outline:0;} QListWidget::item{padding:5px;border-radius:6px;color:#263c3b;} QListWidget::item:selected{background:#dceae4;color:#263c3b;} QLineEdit{padding:8px;background:#fffdf7;color:#263c3b;border:1px solid #d8d2c5;border-radius:6px;} QCheckBox{color:#263c3b;spacing:10px;}");
    const auto defaults=UBPaperInk::defaultTools();
    auto title=[&](const QString &id){auto label=UBPaperInk::toolLabel(id);return label.isEmpty()?(mBottom.value(id)?mBottom.value(id)->text():id):label;};
    auto append=[&](QListWidget *list,const QString &id){if(!mBottom.contains(id)||id=="actionTeachingDash")return;auto item=new QListWidgetItem(UBPaperInk::toolIcon(id),title(id));item->setData(Qt::UserRole,id);item->setToolTip(mBottom.value(id)->toolTip());list->addItem(item);};
    auto populate=[&](bool restore){
        preview->clear();available->clear();search->clear();
        auto order=restore?defaults:settings->value("Teaching/BottomOrder",mDefaultBottom).toStringList();
        order.removeDuplicates();for(const auto &id:mDefaultBottom)if(!order.contains(id))order<<id;
        for(const auto &id:order){const bool shown=restore?defaults.contains(id):settings->value("Teaching/Bottom/"+id,defaults.contains(id)).toBool();append(shown?preview:available,id);}
    };populate(false);
    auto move=[preview](bool backwards){
        if(backwards){for(int row=1;row<preview->count();++row)if(preview->item(row)->isSelected()&&!preview->item(row-1)->isSelected()){auto item=preview->takeItem(row);preview->insertItem(row-1,item);item->setSelected(true);}}
        else for(int row=preview->count()-2;row>=0;--row)if(preview->item(row)->isSelected()&&!preview->item(row+1)->isSelected()){auto item=preview->takeItem(row);preview->insertItem(row+1,item);item->setSelected(true);}
    };
    connect(left,&QPushButton::clicked,&dialog,[move]{move(true);});connect(right,&QPushButton::clicked,&dialog,[move]{move(false);});
    auto transfer=[available,title](QListWidget *from,QListWidget *to){for(int row=0;row<from->count();)if(from->item(row)->isSelected()&&!from->item(row)->isHidden()){auto item=from->takeItem(row);item->setHidden(false);item->setSelected(false);if(to==available)item->setText(title(item->data(Qt::UserRole).toString()));to->addItem(item);}else ++row;};
    connect(add,&QPushButton::clicked,&dialog,[=]{transfer(available,preview);});connect(remove,&QPushButton::clicked,&dialog,[=]{transfer(preview,available);});
    connect(search,&QLineEdit::textChanged,&dialog,[available](const QString &query){for(int i=0;i<available->count();++i)available->item(i)->setHidden(!available->item(i)->text().contains(query,Qt::CaseInsensitive));});
    auto refreshPreview=[=]{const bool large=touch->isChecked(),text=labels->isChecked();preview->setIconSize(large?QSize(34,34):QSize(28,28));preview->setGridSize(QSize(text?(large?110:96):(large?70:54),82));for(int i=0;i<preview->count();++i)preview->item(i)->setText(text?title(preview->item(i)->data(Qt::UserRole).toString()):QString());};
    connect(touch,&QCheckBox::toggled,&dialog,[=]{refreshPreview();});connect(labels,&QCheckBox::toggled,&dialog,[=]{refreshPreview();});
    connect(preview->model(),&QAbstractItemModel::rowsInserted,&dialog,[=]{refreshPreview();});refreshPreview();
    auto apply=[&]{
        QStringList order;for(auto list:{preview,available})for(int row=0;row<list->count();++row){const auto id=list->item(row)->data(Qt::UserRole).toString();order<<id;settings->setValue("Teaching/Bottom/"+id,list==preview);}
        settings->setValue("Teaching/BottomOrder",order);settings->setValue("Teaching/TouchFriendly",touch->isChecked());settings->setValue("Teaching/ToolLabels",labels->isChecked());settings->setValue("Teaching/PenTrayHover",hover->isChecked());settings->setValue("Teaching/PaperInkPages",pages->isChecked());settings->save();
        applyLayout();if(auto lesson=mWindow->findChild<UBLessonTools*>())lesson->applyTouchMode();if(auto paper=mWindow->findChild<UBPaperInk*>())paper->applyPreferences();
        if(wasMaximized&&!mWindow->isMaximized())mWindow->showMaximized();
    };
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Apply|QDialogButtonBox::Cancel|QDialogButtonBox::RestoreDefaults);buttons->button(QDialogButtonBox::Ok)->setText(tr("Done"));layout->addWidget(buttons);
    connect(buttons->button(QDialogButtonBox::Apply),&QPushButton::clicked,&dialog,apply);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults),&QPushButton::clicked,&dialog,[&]{populate(true);touch->setChecked(false);labels->setChecked(true);hover->setChecked(false);pages->setChecked(true);refreshPreview();});
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    mCustomize->setProperty("teachingOpenPenTab",false);
    if(dialog.exec()==QDialog::Accepted)apply();
}

UBGraphExport::UBGraphExport(QWebEngineView *view) : QObject(view), mView(view)
{
    auto channel = new QWebChannel(view);
    channel->registerObject("graphExport", this);
    view->page()->setWebChannel(channel);
}

QString UBGraphExport::transfer(const QString &name, const QString &encoded, bool copy)
{
    static const QRegularExpression allowed(R"(^[A-Za-z0-9_-]{1,100}\.(png|svg|json)$)");
    const auto match = allowed.match(name);
    if (mView->url() != QUrl("qrc:/graphdesk/GraphDesk.html") || !match.hasMatch()
        || encoded.isEmpty() || encoded.size() > 200000000 || mSaving)
        return tr("Cannot export this graph.");
    QScopedValueRollback<bool> saving(mSaving, true);
    const auto data = QByteArray::fromBase64(encoded.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    const auto ext = match.captured(1);
    if (data.isEmpty()) return tr("Empty export.");
    if (copy) {
        const auto image = QImage::fromData(data, "PNG");
        if (image.isNull()) return tr("Cannot copy image.");
        QApplication::clipboard()->setImage(image);
        return {};
    }
    QFileDialog dialog(mView, tr("Save GraphDesk export"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilter(tr("%1 files (*.%2)").arg(ext.toUpper(), ext));
    dialog.setDefaultSuffix(ext);
    dialog.selectFile(name);
    if (dialog.exec() != QDialog::Accepted) return tr("Save cancelled.");
    QSaveFile file(dialog.selectedFiles().first());
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return tr("Could not save graph: %1").arg(file.errorString());
    return {};
}

void UBTeachingTools::openGraphDesk()
{
    if (UBApplication::applicationController->displayMode() != UBApplicationController::Board)
        UBApplication::applicationController->showBoard();
    if (!mGraph) {
        mGraphTab = new QWidget;
        auto layout = new QVBoxLayout(mGraphTab);
        layout->setContentsMargins(0,0,0,0);
        auto buttons = new QHBoxLayout;
        auto insert = new QPushButton(tr("Insert"));
        auto edit = new QPushButton(tr("Edit"));
        auto update = new QPushButton(tr("Update"));
        insert->setToolTip(tr("Insert on current lesson page"));
        edit->setToolTip(tr("Edit selected lesson graph"));
        update->setToolTip(tr("Replace the graph being edited"));
        buttons->addWidget(insert); buttons->addWidget(edit); buttons->addWidget(update);
        connect(update, &QPushButton::clicked, this, [this] { writeGraph(true); });
        layout->addLayout(buttons);
        connect(edit, &QPushButton::clicked, this, &UBTeachingTools::editSelectedGraph);
        mGraph = new QWebEngineView;
        new UBGraphExport(mGraph);
        connect(mGraph, &QWebEngineView::printRequested, mGraph, [this] {
            auto printer = QSharedPointer<QPrinter>::create(QPrinter::HighResolution);
            QPrintDialog dialog(printer.data(), mGraph);
            if (dialog.exec() != QDialog::Accepted) return;
            connect(mGraph, &QWebEngineView::printFinished, mGraph, [this, printer](bool ok) {
                if (!ok) QMessageBox::warning(mGraph, tr("GraphDesk"), tr("Printing failed."));
            }, Qt::SingleShotConnection);
            mGraph->print(printer.data());
        });
        layout->addWidget(mGraph);
        connect(insert, &QPushButton::clicked, this, &UBTeachingTools::insertGraph);
        insert->setEnabled(false); edit->setEnabled(false); update->setEnabled(false);
        connect(mGraph, &QWebEngineView::loadFinished, this, [insert,edit,update](bool ok) {
            insert->setEnabled(ok); edit->setEnabled(ok); update->setEnabled(ok);
        });
        mGraph->load(QUrl("qrc:/graphdesk/GraphDesk.html"));
        mWindow->teachingTabs()->addTab(mGraphTab, tr("GraphDesk Astra"));
    }
    mWindow->teachingTabs()->setCurrentWidget(mGraphTab);
}

void UBTeachingTools::insertGraph() { writeGraph(false); }

void UBTeachingTools::writeGraph(bool replace)
{
    if (!mGraph) return;
    QPointer<UBGraphicsSvgItem> target = replace ? mGraphTarget : nullptr;
    if (replace && !target) {
        QMessageBox::information(mWindow, tr("GraphDesk"), tr("Load a selected graph before updating it."));
        return;
    }
    auto destination = UBApplication::boardController->activeScene();
    QPointer<UBTeachingTools> guard(this);
    mGraph->page()->runJavaScript("JSON.stringify((()=>{validForExport(); return {svg:exportScene(scene(),'key').svg,project:project()}})())",
        [this,guard,target,destination,replace](const QVariant &value) {
            if (!guard) return;
            const auto data = QJsonDocument::fromJson(value.toString().toUtf8()).object();
            QByteArray svg = data.value("svg").toString().toUtf8();
            if (!svg.startsWith("<svg")) {
                QMessageBox::warning(mWindow, tr("GraphDesk"), tr("Fix the graph errors before inserting it."));
                return;
            }
            const QByteArray state = QJsonDocument(data.value("project").toObject()).toJson(QJsonDocument::Compact).toBase64();
            const int end = svg.indexOf('>');
            svg.insert(end+1, "<metadata id=\"graphdesk-project\">" + state + "</metadata>");
            auto board = UBApplication::boardController;
            if (!destination || board->activeScene() != destination) {
                QMessageBox::information(mWindow, tr("GraphDesk"), tr("The lesson page changed. Insert the graph again."));
                return;
            }
            if (replace) {
                if (!target || target->scene() != destination) {
                    QMessageBox::information(mWindow, tr("GraphDesk"), tr("The loaded graph is no longer on this lesson page."));
                    return;
                }
                const auto before = target->fileData();
                target->setTeachingSvg(svg); target->commitTeachingSvg(before);
            } else
                destination->addSvg(QUrl(), board->controlView()->mapToScene(board->controlView()->viewport()->rect().center()), svg);
            mWindow->teachingTabs()->setCurrentIndex(0);
            mWindow->actionSelector->trigger();
        });
}

QByteArray UBTeachingTools::shapeSvg(const QRectF &r) const
{
    return QString("<svg xmlns='http://www.w3.org/2000/svg' width='%1' height='%2' viewBox='0 0 %1 %2' data-shape-sides='%3'><metadata id='teaching-shape'>%4</metadata><g stroke='%5' fill='%6' stroke-width='%7' stroke-linejoin='round' fill-opacity='1' stroke-dasharray='none'>%8</g></svg>")
        .arg(r.width()+24).arg(r.height()+24).arg(mPolygonSides->value()).arg(mShapeType)
        .arg(mShapeBorder.name(),mNoFill?"none":mShapeFill.name()).arg(mShapeWidth->currentData().toDouble())
        .arg(UBShapeGeometry::elements(mShapeType,QRectF(12,12,r.width(),r.height()),mPolygonSides->value())).toUtf8();
}

void UBTeachingTools::finishShapeTool()
{
    cancelShapeDrag();mShapeDrawing=false;mShapes->setChecked(false);mShapeBar->hide();
    UBApplication::boardController->controlView()->viewport()->unsetCursor();
}

void UBTeachingTools::cancelShapeDrag()
{
    if (mShapePreview && mShapeScene) { mShapeScene->removeItem(mShapePreview); delete mShapePreview; }
    mShapePreview=nullptr; mShapeDragging=false; mShapeScene.clear();
}

void UBTeachingTools::updateShapeControls()
{
    const int type=mShapeType;
    mPolygonControls->setVisible(type==UBShapeGeometry::RegularPolygon);
    layoutShapeToolbar();
    const int choice=type==1?0:type==2?4:type==6||type==7?9:type;
    mShapeChoices[choice]->setChecked(true);
}

void UBTeachingTools::armShape(int type)
{
    if(auto cover=mWindow->findChild<QAction*>("actionLessonCover");cover&&cover->isChecked())cover->trigger();
    cancelShapeDrag(); mShapeTarget.clear();
    mWindow->teachingTabs()->setCurrentIndex(0);
    mWindow->actionSelector->trigger();
    if(auto scene=UBApplication::boardController->activeScene()) scene->clearSelection();
    mShapeType=type; mShapeChoices[type]->setChecked(true); mShapeDrawing=true;
    updateShapeControls();
    UBApplication::boardController->controlView()->viewport()->setCursor(Qt::CrossCursor);
    mShapeBar->show(); mShapes->setChecked(true); applyShapeStyle();
}

void UBTeachingTools::shapeDialog()
{
    if (!mShapes->isChecked()) {
        finishShapeTool();
        UBApplication::boardController->controlView()->viewport()->unsetCursor(); return;
    }
    if(auto cover=mWindow->findChild<QAction*>("actionLessonCover");cover&&cover->isChecked())cover->trigger();
    mWindow->teachingTabs()->setCurrentIndex(0); mWindow->actionSelector->trigger(); mShapeBar->show(); mShapes->setChecked(true); syncShapeSelection();
    if (!mShapeTarget) armShape(mShapeType);
}

void UBTeachingTools::syncShapeSelection()
{
    if (mShapeDragging) return;
    mShapeTarget.clear();
    if(auto scene=UBApplication::boardController->activeScene())
        for(auto item:scene->selectedItems()) if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))
            if(svg->isTeachingShape()) { mShapeTarget=svg; break; }
    if (!mShapeTarget) return;
    mShapeDrawing=false; UBApplication::boardController->controlView()->viewport()->unsetCursor();
    QDomDocument doc; doc.setContent(mShapeTarget->fileData());
    auto groups=doc.elementsByTagName("g"); if(groups.isEmpty())return;
    const auto g=groups.at(0).toElement();
    mSyncingShape=true;
    auto metadata=doc.elementsByTagName("metadata");
    if(!metadata.isEmpty())mShapeType=qBound(0,metadata.at(0).toElement().text().toInt(),15);
    mPolygonSides->setValue(qBound(3,doc.documentElement().attribute("data-shape-sides","5").toInt(),20));
    updateShapeControls();
    mNoBorder=g.attribute("stroke")=="none"; if(!mNoBorder)mShapeBorder=QColor(g.attribute("stroke"));
    mNoFill=g.attribute("fill","none")=="none"; if(!mNoFill)mShapeFill=QColor(g.attribute("fill"));
    const double width=g.attribute("stroke-width","3").toDouble();
    int index=mShapeWidth->findData(width);
    if(index<0) {mShapeWidth->addItem(QString::number(width),width);index=mShapeWidth->count()-1;}
    mShapeWidth->setCurrentIndex(index);

    applyShapeStyle(); mSyncingShape=false;
}

void UBTeachingTools::applyShapeStyle()
{
    auto icon=[](QColor colour,bool none) {QPixmap p(22,22);p.fill(Qt::transparent);QPainter painter(&p);painter.setPen(QPen(Qt::gray,1));painter.setBrush(none?QColor(Qt::white):colour);painter.drawRect(1,1,19,19);if(none){painter.setPen(QPen(Qt::red,2));painter.drawLine(2,20,20,2);}return QIcon(p);};
    mBorderButton->setIcon(icon(mShapeBorder,mNoBorder));mFillButton->setIcon(icon(mShapeFill,mNoFill));
    if(mSyncingShape)return;
    auto settings=UBSettings::settings();settings->setValue("Teaching/ShapeBorder",mShapeBorder);settings->setValue("Teaching/ShapeFill",mShapeFill);
    settings->setValue("Teaching/ShapeNoBorder",mNoBorder);settings->setValue("Teaching/ShapeNoFill",mNoFill);
    settings->setValue("Teaching/ShapeWidth",mShapeWidth->currentData());
    settings->setValue("Teaching/ShapeType",mShapeType);
    settings->setValue("Teaching/PolygonSides",mPolygonSides->value());
    if(!mShapeTarget || mShapeTarget->scene()!=UBApplication::boardController->activeScene())return;
    const auto before=mShapeTarget->fileData(); QDomDocument doc;doc.setContent(before);
    auto groups=doc.elementsByTagName("g");if(groups.isEmpty())return;auto g=groups.at(0).toElement();
    g.setAttribute("stroke",mShapeBorder.name());g.setAttribute("fill",mNoFill?"none":mShapeFill.name());
    g.setAttribute("stroke-width",QString::number(mShapeWidth->currentData().toDouble()));
    g.setAttribute("fill-opacity","1");
    g.setAttribute("stroke-dasharray","none");
    // Selection synchronization must not rewrite SVGs or add undo commands.
    QDomDocument old;old.setContent(before);
    const auto oldGroup=old.elementsByTagName("g").at(0).toElement();
    bool changed=false;
    for(const auto name:{"stroke","fill","stroke-width","fill-opacity","stroke-dasharray"})
        changed |= oldGroup.attribute(name,QString(name)=="fill-opacity"?"1":QString(name)=="stroke-dasharray"?"none":"") != g.attribute(name);
    if(changed){mShapeTarget->setTeachingSvg(doc.toByteArray());mShapeTarget->commitTeachingSvg(before);}

}

void UBTeachingTools::layoutShapeToolbar()
{
    const bool touch = UBSettings::settings()->value("Teaching/TouchFriendly", false).toBool();
    const int height = UBPaperInk::optionRowHeight(touch);
    auto panel = mShapeLayout->parentWidget();
    const auto margins = mShapeBar->layout()->contentsMargins();
    const int inner = height - margins.top() - margins.bottom();
    for (auto button : panel->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly))
        button->setFixedHeight(inner);
    mPolygonSides->setFixedHeight(inner);
    panel->setFixedHeight(inner);
    mShapeBar->setFixedHeight(height);

    // Keep the appearance controls accessible on narrow displays.
    auto choices = mShapeLayout->itemAt(0)->layout();
    auto more = panel->findChild<QToolButton*>("shapeOverflow");
    const int cell = touch ? 44 : 38;
    const int available = mWindow->width() - margins.left() - margins.right()
        - mShapeLayout->itemAt(1)->sizeHint().width() - 2 * mShapeLayout->spacing();
    const int count = choices->count() - 1;
    const int capacity = qMax(1, available / (cell + choices->spacing()));
    const int shown = capacity >= count ? count : capacity - 1;
    more->setFixedWidth(cell);
    more->setVisible(shown < count);
    QList<QAction*> hidden;
    for (int i = 0; i < count; ++i) {
        auto choice = qobject_cast<QToolButton*>(choices->itemAt(i)->widget());
        choice->setFixedWidth(cell);
        choice->setVisible(i < shown);
        if (i >= shown) hidden.append(choice->defaultAction());
    }
    if (more->menu()->actions() != hidden) {
        more->menu()->clear();
        more->menu()->addActions(hidden);
    }
}

void UBTeachingTools::createShapeToolbar()
{
    auto settings=UBSettings::settings();
    mShapeBorder=settings->value("Teaching/ShapeBorder",QColor(Qt::black)).value<QColor>();
    mShapeFill=settings->value("Teaching/ShapeFill",QColor("#ffdd00")).value<QColor>();
    mNoBorder=false;mNoFill=settings->value("Teaching/ShapeNoFill",true).toBool();
    mShapeType=qBound(0,settings->value("Teaching/ShapeType",0).toInt(),15);if(mShapeType==1)mShapeType=0;if(mShapeType==2)mShapeType=4;if(mShapeType==6||mShapeType==7)mShapeType=9;
    mShapeBar=new QToolBar(tr("Shape controls"),mWindow);mShapeBar->setObjectName("lessonShapeToolbar");
    mShapeBar->setMovable(false);mShapeBar->setFloatable(false);mShapeBar->setIconSize(QSize(26,26));
    mShapeBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mShapeBar->setStyleSheet("QToolBar {spacing:4px;padding:4px;} QToolButton {height:32px;min-width:30px;padding:2px;} QComboBox {min-height:28px;}");
    mWindow->addToolBarBreak(Qt::TopToolBarArea);mWindow->addToolBar(Qt::TopToolBarArea,mShapeBar);
    auto panel = new QWidget(mShapeBar);
    panel->setObjectName("compactShapePanel");
    mShapeLayout = new QBoxLayout(QBoxLayout::LeftToRight, panel);
    mShapeLayout->setContentsMargins(0, 0, 0, 0);
    mShapeLayout->setSpacing(8);
    auto shapes = new QHBoxLayout;
    shapes->setSpacing(2);
    mShapeLayout->addLayout(shapes);
    auto appearance = new QHBoxLayout;
    appearance->setSpacing(3);
    mShapeLayout->addLayout(appearance);
    mShapeLayout->addStretch();
    mPolygonSides=new QSpinBox(panel);mPolygonSides->setObjectName("lessonPolygonSides");mPolygonSides->setRange(3,20);mPolygonSides->setValue(qBound(3,settings->value("Teaching/PolygonSides",5).toInt(),20));
    mShapeBar->addWidget(panel);
    auto group=new QActionGroup(this);group->setExclusive(true);
    const QStringList names={tr("Rectangle"),tr("Square"),tr("Circle"),tr("Triangle"),tr("Ellipse"),tr("Right triangle"),tr("Diamond"),tr("Pentagon"),tr("Parallelogram"),tr("Regular polygon"),tr("Cylinder"),tr("Rectangular prism"),tr("Square-based pyramid"),tr("Cone"),tr("Sphere"),tr("Triangular prism")};
    const QList<int> order={0,4,3,5,8,9,10,11,12,13,14,15};
    const QMap<int, QString> shortcuts = {
        {0, tr("Ctrl + Shift: square")}, {3, tr("Ctrl + Shift: equilateral triangle")},
        {4, tr("Ctrl + Shift: circle")}, {8, tr("Ctrl + Shift: rhombus")}
    };
    for(int i=0;i<names.size();++i) {
        QPixmap pix(36,30);pix.fill(Qt::transparent);QPainter painter(&pix);painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(QColor("#273b3b"),1.4));painter.setBrush(Qt::NoBrush);
        auto paths=UBShapeGeometry::paths(i,(i==9||i==14)?QRectF(7,4,22,22):QRectF(4,4,28,22),mPolygonSides->value());painter.drawPath(paths.visible);painter.drawPath(paths.marker);auto pen=painter.pen();pen.setStyle(Qt::DashLine);painter.setPen(pen);painter.drawPath(paths.hidden);painter.end();
        auto action=new QAction(QIcon(pix),names[i],mShapeBar);
        action->setObjectName(QString("lessonShape%1").arg(i));action->setCheckable(true);group->addAction(action);mShapeChoices<<action;
        connect(action,&QAction::triggered,this,[this,i]{armShape(i);});
    }
    for (int type : order) {
        auto choice = new QToolButton(panel);
        choice->setDefaultAction(mShapeChoices.at(type));
        const auto name = names.at(type);
        choice->setToolTip(shortcuts.contains(type) ? name + "\n" + shortcuts.value(type) : name);
        choice->setAccessibleName(name);
        choice->setIconSize(QSize(34, 28));
        shapes->addWidget(choice);
    }
    auto more = new QToolButton(panel);
    more->setObjectName("shapeOverflow");
    more->setIcon(UBPaperInk::toolIcon("more"));
    more->setToolTip(tr("More shapes"));
    more->setMenu(new QMenu(more));
    more->setPopupMode(QToolButton::InstantPopup);
    shapes->addWidget(more);
    mShapeType=qBound(0,settings->value("Teaching/ShapeType",0).toInt(),15);if(mShapeType==1)mShapeType=0;if(mShapeType==2)mShapeType=4;if(mShapeType==6||mShapeType==7)mShapeType=9;mShapeChoices[mShapeType]->setChecked(true);
    auto colourButton=[&](const QString &text,bool border) {
        auto button=new QToolButton;button->setText(text);button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);button->setPopupMode(QToolButton::InstantPopup);
        button->setObjectName(border?"lessonShapeBorder":"lessonShapeFill");auto menu=new QMenu(button);button->setMenu(menu);
        if(!border){auto none=menu->addAction(tr("No fill"));none->setObjectName("lessonShapeNoFill");
        connect(none,&QAction::triggered,this,[this]{mNoFill=true;applyShapeStyle();});}
        auto panel=new QWidget;auto grid=new QGridLayout(panel);grid->setContentsMargins(5,5,5,5);
        auto settings = UBSettings::settings();
        auto drawing = UBDrawingController::drawingController();
        const int count = settings->penColors(false).size();
        for (int i = 0; i < count; ++i) {
            auto swatch = new QToolButton(panel);
            swatch->setFixedSize(30, 28);
            swatch->setContextMenuPolicy(Qt::CustomContextMenu);
            auto updateSwatch = [swatch, settings, i] {
                const auto colour = settings->penColors(false).at(i);
                swatch->setStyleSheet(QString("QToolButton {background:%1;border:1px solid #777;}").arg(colour.name()));
                swatch->setToolTip(tr("%1 · Right-click to change").arg(colour.name()));
            };
            updateSwatch();
            connect(drawing, &UBDrawingController::colorPaletteChanged, swatch, updateSwatch);
            grid->addWidget(swatch, i / 5, i % 5);
            connect(swatch, &QToolButton::clicked, this, [this, border, settings, i, menu] {
                const auto colour = settings->penColors(false).at(i);
                if (border) {
                    mNoBorder = false;
                    mShapeBorder = colour;
                } else {
                    mNoFill = false;
                    mShapeFill = colour;
                }
                applyShapeStyle();
                menu->close();
            });
            connect(swatch, &QWidget::customContextMenuRequested, this, [this, menu, i] {
                menu->close();
                QTimer::singleShot(0, this, [this, i] { UBPaperInk::editPaletteColour(mWindow, i, false, false); });
            });
        }
        auto wrapper=new QWidgetAction(menu);wrapper->setDefaultWidget(panel);menu->addAction(wrapper);
        auto custom=menu->addAction(tr("Custom colour…"));connect(custom,&QAction::triggered,this,[this,border]{auto c=QColorDialog::getColor(border?mShapeBorder:mShapeFill,mWindow);if(!c.isValid())return;if(border){mNoBorder=false;mShapeBorder=c;}else{mNoFill=false;mShapeFill=c;}applyShapeStyle();});
        appearance->addWidget(button);return button;
    };
    mBorderButton=colourButton(tr("Border"),true);mFillButton=colourButton(tr("Fill"),false);
    appearance->addWidget(new QLabel(tr("Width")));mShapeWidth=new QComboBox(panel);mShapeWidth->setObjectName("lessonShapeWidth");
    for(double w:{1.,2.,3.,5.,8.,12.})mShapeWidth->addItem(QString::number(w),w);
    mShapeWidth->setCurrentIndex(qMax(0,mShapeWidth->findData(settings->value("Teaching/ShapeWidth",3.).toDouble())));mShapeWidth->hide();
    mPolygonControls=new QWidget(panel);auto polygonRow=new QHBoxLayout(mPolygonControls);polygonRow->setContentsMargins(0,0,0,0);polygonRow->addWidget(new QLabel(tr("Sides")));polygonRow->addWidget(mPolygonSides);appearance->addWidget(mPolygonControls);mPolygonControls->setVisible(mShapeType==9);
    connect(mPolygonSides,QOverload<int>::of(&QSpinBox::valueChanged),this,[this]{
        if(mSyncingShape)return;
        if(mShapeTarget&&mShapeType==9){auto before=mShapeTarget->fileData();auto bounds=mShapeTarget->boundingRect().adjusted(12,12,-12,-12);mShapeTarget->setTeachingSvg(shapeSvg(bounds));mShapeTarget->commitTeachingSvg(before);}
        applyShapeStyle();
    });
    connect(mShapeWidth,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{applyShapeStyle();});
    auto widthGroup=new QButtonGroup(panel);widthGroup->setExclusive(true);
    for(int i=0;i<3;++i){const double width=QList<double>{1.,3.,8.}[i];auto button=new QToolButton(panel);button->setObjectName(QString("compactShapeWidth%1").arg(i));button->setToolTip(QStringList{tr("Thin"),tr("Medium"),tr("Thick")}[i]);button->setCheckable(true);widthGroup->addButton(button);
        QPixmap pix(30,18);pix.fill(Qt::transparent);QPainter painter(&pix);painter.setPen(QPen(QColor("#273b3b"),QList<double>{1.,3.,6.}[i]));painter.drawLine(3,9,27,9);painter.end();button->setIcon(QIcon(pix));button->setIconSize(QSize(23,18));appearance->addWidget(button);
        connect(button,&QToolButton::clicked,this,[this,width]{mShapeWidth->setCurrentIndex(mShapeWidth->findData(width));});auto sync=[this,button,width]{button->setChecked(qFuzzyCompare(mShapeWidth->currentData().toDouble(),width));};connect(mShapeWidth,QOverload<int>::of(&QComboBox::currentIndexChanged),button,[sync](int){sync();});sync();}
    auto close=new QToolButton(panel);close->setIcon(UBPaperInk::toolIcon("close"));close->setIconSize(QSize(22,22));close->setToolTip(tr("Close shape controls"));appearance->addWidget(close);connect(close,&QToolButton::clicked,this,[this]{mShapes->setChecked(false);shapeDialog();});
    auto attach=[this]{cancelShapeDrag();mShapeDrawing=false;QObject::disconnect(mShapeSelectionConnection);if(auto scene=UBApplication::boardController->activeScene())mShapeSelectionConnection=connect(scene.get(),&QGraphicsScene::selectionChanged,this,&UBTeachingTools::syncShapeSelection);syncShapeSelection();};
    connect(UBApplication::boardController,&UBBoardController::activeSceneChanged,this,attach);attach();
    connect(UBApplication::undoStack,&QUndoStack::indexChanged,this,[this](int){syncShapeSelection();});
    connect(UBDrawingController::drawingController(),&UBDrawingController::stylusToolChanged,this,[this](int tool,int){if(tool!=UBStylusTool::Selector)finishShapeTool();});
    connect(mWindow->actionSelector,&QAction::triggered,this,&UBTeachingTools::finishShapeTool);
    connect(mWindow->teachingTabs(),&QTabWidget::currentChanged,this,[this](int index){if(index!=0){cancelShapeDrag();mShapeDrawing=false;mShapeBar->hide();mShapes->setChecked(false);}});
    connect(mWindow->boardToolBar,&QToolBar::visibilityChanged,this,[this](bool visible){if(!visible){cancelShapeDrag();mShapeDrawing=false;mShapeBar->hide();mShapes->setChecked(false);}});
    connect(qApp,&QCoreApplication::aboutToQuit,this,[this] {
        cancelShapeDrag(); mShapeDrawing=false; mShapeTarget.clear();
        qApp->removeEventFilter(this);
        QObject::disconnect(mShapeSelectionConnection);
        QObject::disconnect(UBApplication::undoStack,nullptr,this,nullptr);
        QObject::disconnect(UBApplication::boardController,nullptr,this,nullptr);
        QObject::disconnect(UBDrawingController::drawingController(),nullptr,this,nullptr);
    });
    updateShapeControls();mSyncingShape=true;applyShapeStyle();mSyncingShape=false;mShapeBar->hide();
}

void UBTeachingTools::editSelectedGraph()
{
    auto scene = UBApplication::boardController->activeScene();
    if (!scene || !mGraph) return;
    for (auto item : scene->selectedItems()) {
        auto svg = dynamic_cast<UBGraphicsSvgItem*>(item);
        if (!svg) continue;
        QDomDocument doc; doc.setContent(svg->fileData());
        auto metadata = doc.elementsByTagName("metadata");
        for (int i = 0; i < metadata.size(); ++i) {
            auto element = metadata.at(i).toElement();
            if (element.attribute("id") != "graphdesk-project") continue;
            const auto state = QJsonDocument::fromJson(QByteArray::fromBase64(element.text().toLatin1()));
            if (!state.isObject()) continue;
            mGraphTarget = svg;
            mGraph->page()->runJavaScript(QString("importProject(%1)").arg(QString::fromUtf8(state.toJson(QJsonDocument::Compact))));
            return;
        }
    }
    QMessageBox::information(mWindow, tr("GraphDesk"), tr("Select an inserted GraphDesk graph on the Lesson tab first."));
}
