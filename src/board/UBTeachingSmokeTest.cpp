// SPDX-License-Identifier: GPL-3.0-only
#include "UBTeachingSmokeTest.h"
#include "UBLessonTools.h"
#include "UBPaperInk.h"
#include "UBMathFormulaTest.h"
#include <QtWidgets>
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QJsonDocument>
#include <QJsonObject>
#include "core/UBApplication.h"
#include "core/UBSettings.h"
#include "gui/UBMainWindow.h"
#include "gui/UBStylusPalette.h"
#include "gui/UBToolbarButtonGroup.h"
#include "adaptors/UBSvgSubsetAdaptor.h"
#include "domain/UBGraphicsItemTransformUndoCommand.h"
#include "domain/UBGraphicsItemDelegate.h"
#include "domain/UBGraphicsDelegateFrame.h"
#include "domain/UBShapeGeometry.h"
#include "UBBoardController.h"
#include "UBBoardView.h"
#include <QDomDocument>
#include "UBDrawingController.h"
#include "domain/UBGraphicsScene.h"
#include "domain/UBGraphicsSvgItem.h"
#include "domain/UBGraphicsTextItem.h"
#include "gui/UBZoomPalette.h"
#include "domain/UBMathFormula.h"
#include "domain/UBQuadraticFormula.h"
#include "domain/UBGraphicsStrokesGroup.h"
#include "document/UBDocumentProxy.h"
#include "document/UBDocument.h"
#include "document/UBDocumentController.h"
#include "gui/UBDocumentThumbnailWidget.h"
#include "gui/UBThumbnailScene.h"
#include "gui/UBThumbnail.h"
#include "core/UBDocumentManager.h"
#include "core/UBPersistenceManager.h"
#include "core/UBApplicationController.h"
#include "core/UBSetting.h"
#include "core/UBShortcutManager.h"
#include "adaptors/UBExportPDF.h"
#include "adaptors/UBExportFullPDF.h"
#include "adaptors/UBImportPDF.h"
#include "adaptors/UBThumbnailAdaptor.h"
#include "pdf/PDFRenderer.h"
#include <QPdfWriter>
#include <QSvgRenderer>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#include <dbghelp.h>
#include <cstdio>
#pragma comment(lib, "dbghelp.lib")
namespace {
LONG CALLBACK recordTeachingCrash(EXCEPTION_POINTERS *exception) {
    const DWORD code = exception->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION
        && code != EXCEPTION_STACK_OVERFLOW && code != 0xC000041D) return EXCEPTION_CONTINUE_SEARCH;
    FILE *file = nullptr;
    fopen_s(&file, "teaching-crash.log", "a");
    if (!file) return EXCEPTION_CONTINUE_SEARCH;
    fprintf(file, "Exception %08lx at %p\n", code, exception->ExceptionRecord->ExceptionAddress);
    fflush(file);
    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize(process, nullptr, TRUE);
    CONTEXT context = *exception->ContextRecord;
    STACKFRAME64 frame = {};
    frame.AddrPC.Offset = context.Rip; frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Rbp; frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Rsp; frame.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 48; ++i) {
        char buffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME] = {};
        auto symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO); symbol->MaxNameLen = MAX_SYM_NAME;
        DWORD64 displacement = 0;
        if (SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol))
            fprintf(file, "%s + %llu", symbol->Name, displacement);
        else fprintf(file, "0x%llx", frame.AddrPC.Offset);
        IMAGEHLP_LINE64 line = {}; line.SizeOfStruct = sizeof(line); DWORD offset = 0;
        if (SymGetLineFromAddr64(process, frame.AddrPC.Offset, &offset, &line))
            fprintf(file, " (%s:%lu)", line.FileName, line.LineNumber);
        fprintf(file, "\n");
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame,
            &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) break;
    }
    fclose(file);
    return EXCEPTION_CONTINUE_SEARCH;
}
}
#endif
void installTeachingCrashDiagnostics() {
#ifdef Q_OS_WIN
    AddVectoredExceptionHandler(1, recordTeachingCrash);
#endif
}

int teachingLiveStrokeCount();
qint64 teachingLiveStrokePointCount();
qint64 teachingLivePolygonCount();

namespace {
bool checkPreferencesRedesign(QString *error)
{
    auto settings=UBSettings::settings();auto window=UBApplication::mainWindow;
    const auto touch=settings->value("Teaching/TouchFriendly",false),labels=settings->value("Teaching/ToolLabels",true),pages=settings->value("Teaching/PaperInkPages",true);
    const auto palette=settings->boardPenLightBackgroundSelectedColors->get(),order=settings->value("Teaching/BottomOrder"),home=settings->webHomePage->get();
    const auto penWidth=settings->boardPenFineWidth->get();const auto folder=UBSettings::userDocumentDirectory(),pending=settings->pendingDocumentDirectory();
    auto cleared=new QAction("Preferences clear-binding probe",window);cleared->setObjectName("actionPreferencesClearProbe");cleared->setShortcut(QKeySequence("Ctrl+Shift+F11"));cleared->setProperty("builtIn",true);
    settings->setValue("Shortcut/actionPreferencesClearProbe",QStringList{QString(),QString(),QString()});
    UBShortcutManager::shortcutManager()->addActions("Preferences regression",{cleared});
    if(!cleared->shortcut().isEmpty()){*error="An intentionally empty shortcut was replaced by its default";return false;}
    bool checked=false,good=true,shortcutChanged=false;QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&]{
        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto nav=dialog?dialog->findChild<QListWidget*>("preferencesNavigation"):nullptr;
        if(!nav||checked)return;checked=true;timer.stop();
        auto search=dialog->findChild<QLineEdit*>("preferencesSearch");auto tabs=dialog->findChild<QTabWidget*>("mainTabWidget");
        good=search&&tabs&&nav->count()==8&&tabs->count()==8&&tabs->tabBar()->isHidden();
        auto touchBox=dialog->findChild<QCheckBox*>("preferencesTouchControls");auto labelsBox=dialog->findChild<QCheckBox*>("preferencesToolLabels");auto pagesBox=dialog->findChild<QCheckBox*>("preferencesShowPages");
        good=good&&touchBox&&labelsBox&&pagesBox&&dialog->findChild<QPushButton*>("preferencesCustomizeWorkspace");
        if(good){
            const bool previous=touchBox->isChecked();touchBox->click();good=good&&settings->value("Teaching/TouchFriendly").toBool()!=previous;touchBox->click();
            labelsBox->click();auto pen=window->findChild<QToolButton*>("paper-actionPen");good=good&&pen&&pen->toolButtonStyle()==(labelsBox->isChecked()?Qt::ToolButtonTextUnderIcon:Qt::ToolButtonIconOnly);labelsBox->click();
            pagesBox->click();good=good&&settings->value("Teaching/PaperInkPages").toBool()==pagesBox->isChecked();pagesBox->click();
            search->setText("projector");good=good&&nav->currentItem()->data(Qt::UserRole).toString()=="projector";search->clear();
            search->setText("no-such-setting-987");good=good&&!tabs->isVisible();search->clear();
            // Exercise the real shortcut editor, then restore the saved binding.
            nav->setCurrentRow(4);auto table=dialog->findChild<QTableView*>("preferencesShortcuts");auto edit=dialog->findChild<QPushButton*>("preferencesEditShortcut");
            auto model=UBShortcutManager::shortcutManager();QModelIndex target;
            for(int row=0;row<model->rowCount();++row)if(model->index(row,0).data().toString().remove('&')==window->actionPen->text().remove('&')){target=model->index(row,2);break;}
            const auto oldKey=target.data(UBShortcutManager::PrimaryShortcutRole);auto proxy=table?qobject_cast<QSortFilterProxyModel*>(table->model()):nullptr;
            if(target.isValid()&&proxy&&edit){
                table->selectRow(proxy->mapFromSource(target).row());
                QTimer::singleShot(0,dialog,[&]{auto editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!editor||editor->objectName()!="preferencesShortcutEditor")return;
                    auto key=editor->findChild<QKeySequenceEdit*>("preferencesShortcutKey");auto buttons=editor->findChild<QDialogButtonBox*>();if(key&&buttons){key->setKeySequence(QKeySequence("Ctrl+Alt+Shift+F12, Ctrl+Alt+Shift+F11"));buttons->button(QDialogButtonBox::Save)->click();shortcutChanged=target.data(UBShortcutManager::PrimaryShortcutRole).toString()==QKeySequence("Ctrl+Alt+Shift+F12, Ctrl+Alt+Shift+F11").toString();}if(editor->isVisible())editor->reject();});
                edit->click();model->setData(target,oldKey);
            }
            good=good&&shortcutChanged&&target.data(UBShortcutManager::ShortcutsRole).toStringList().contains(oldKey.toString());
            const QDir output(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir());
            for(int row=0;row<nav->count();++row){nav->setCurrentRow(row);QApplication::processEvents();dialog->grab().save(output.filePath("preferences-"+nav->item(row)->data(Qt::UserRole).toString()+"-window.png"));}
            for(const auto &name : {"preferencesWritingTabs","preferencesAboutTabs"}) {
                auto inner=dialog->findChild<QTabWidget*>(name);good=good&&inner;
                if(!inner)continue;
                nav->setCurrentRow(QString(name)=="preferencesWritingTabs"?1:7);
                for(int selected=0;selected<inner->count();++selected) {
                    inner->setCurrentIndex(selected);QApplication::processEvents();
                    for(int page=0;page<inner->count();++page)good=good&&(inner->widget(page)->isVisible()==(page==selected));
                    if(QString(name)=="preferencesWritingTabs"&&selected==1)dialog->grab().save(output.filePath("preferences-highlighter-window.png"));
                }
                inner->setCurrentIndex(0);
            }
            nav->setCurrentRow(0);
            auto reset=dialog->findChild<QPushButton*>("defaultSettingsButton");
            QTimer::singleShot(0,dialog,[]{if(auto question=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))question->button(QMessageBox::Yes)->click();});
            reset->click();good=good&&!touchBox->isChecked()&&labelsBox->isChecked()&&pagesBox->isChecked();
            good=good&&settings->value("Teaching/BottomOrder")==order&&settings->boardPenLightBackgroundSelectedColors->get()==palette&&settings->boardPenFineWidth->get()==penWidth;
            good=good&&UBSettings::userDocumentDirectory()==folder&&settings->pendingDocumentDirectory()==pending;
            nav->setCurrentRow(6);dialog->findChild<QLineEdit*>("webHomePage")->setText("https://example.org/mathscrap-preferences-test");
        }
        dialog->close(); // Window-close must save the same fields as Done.
    });
    timer.start(50);window->actionPreferences->trigger();timer.stop();
    // Let native window activation return from the modal dialog before the next
    // test sends pointer events to the board. A real user cannot click this early.
    QEventLoop activation;QTimer::singleShot(100,&activation,&QEventLoop::quit);activation.exec();
    good=good&&settings->webHomePage->get().toString()=="https://example.org/mathscrap-preferences-test";
    settings->webHomePage->set(home);settings->setValue("Teaching/TouchFriendly",touch);settings->setValue("Teaching/ToolLabels",labels);settings->setValue("Teaching/PaperInkPages",pages);settings->save();
    if(auto paper=window->findChild<UBPaperInk*>())paper->applyPreferences();
    if(!checked||!good){*error="Preferences navigation, live workspace controls, shortcut editing, scoped reset or window-close persistence failed";return false;}
    window->setProperty("preferencesRedesignChecked",true);return true;
}

bool checkSelectionOrigin(QString *error)
{
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;
    auto view=board->controlView();auto settings=UBSettings::settings();
    const auto savedPages=settings->value("Teaching/PaperInkPages",true);
    const int savedTool=UBDrawingController::drawingController()->stylusTool();
    const qreal savedZoom=board->currentZoom();
    auto manager=UBPersistenceManager::persistenceManager();
    auto doc=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Selection origin regression",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();
    const bool undoEnabled=scene->isURStackIsEnabled();scene->setURStackEnable(false);
    bool good=true;QString failure;
    for(bool pages : {false,true}) {
        settings->setValue("Teaching/PaperInkPages",pages);
        if(auto paper=window->findChild<UBPaperInk*>())paper->applyPreferences();
        QApplication::processEvents();
        for(qreal zoom : {0.75,1.0,1.6}) {
            board->zoom(zoom/board->currentZoom(),view->mapToScene(view->viewport()->rect().center()));
            QApplication::processEvents();
            const QPoint first(200,140),last(360,260);
            const QByteArray svg="<svg xmlns='http://www.w3.org/2000/svg' width='20' height='20'><rect width='20' height='20' fill='#147d92'/></svg>";
            auto inside=scene->addSvg(QUrl(),view->mapToScene(QPoint(280,200)),svg);
            auto outside=scene->addSvg(QUrl(),view->mapToScene(QPoint(80,200)),svg);
            auto partial=scene->addSvg(QUrl(),view->mapToScene(QPoint(360,200)),svg);
            for(bool reverse : {false,true}) {
                window->actionSelector->trigger();scene->deselectAllItems();
                const QPoint start=reverse?last:first,end=reverse?first:last;
                QMouseEvent press(QEvent::MouseButtonPress,QPointF(start),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view->viewport(),&press);
                QMouseEvent move(QEvent::MouseMove,QPointF(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view->viewport(),&move);
                QRubberBand *band=nullptr;for(auto candidate:view->findChildren<QRubberBand*>())if(candidate->isVisible())band=candidate;
                const QRect expected=QRect(start,end).normalized();
                if(!band||band->mapToGlobal(QPoint())!=view->viewport()->mapToGlobal(expected.topLeft())||band->size()!=expected.size()||!inside->isSelected()||outside->isSelected()||partial->isSelected()) {
                    good=false;failure=QString("Selection rectangle origin or hit test mismatch (Pages=%1, zoom=%2, reverse=%3)").arg(pages).arg(zoom).arg(reverse);
                }
                if(pages&&zoom==1.0&&!reverse)window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("selection-origin-window.png"));
                QMouseEvent release(QEvent::MouseButtonRelease,QPointF(end),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view->viewport(),&release);
                if(view->findChild<QRubberBand*>()) {good=false;failure="Selection rectangle remained after pointer release";}
            }
            // UBCoreGraphicsScene owns detached items until scene teardown.
            scene->removeItem(inside);scene->removeItem(outside);scene->removeItem(partial);
        }
    }
    scene->setURStackEnable(undoEnabled);
    settings->setValue("Teaching/PaperInkPages",savedPages);settings->save();
    if(auto paper=window->findChild<UBPaperInk*>())paper->applyPreferences();
    board->zoom(savedZoom/board->currentZoom(),view->mapToScene(view->viewport()->rect().center()));
    UBDrawingController::drawingController()->setStylusTool(static_cast<UBStylusTool::Enum>(savedTool));
    QApplication::processEvents();
    if(!good){*error=failure;return false;}
    window->setProperty("selectionOriginChecked",true);return true;
}

bool checkExploratoryInteractions(QString *error)
{
    auto fail = [error](const QString &message) { *error = message; return false; };
    auto window = UBApplication::mainWindow;
    auto board = UBApplication::boardController;
    auto view = board->controlView();
    auto settings = UBSettings::settings();
    auto manager = UBPersistenceManager::persistenceManager();
    auto doc = manager->createNewDocument(UBPersistenceManager::myDocumentsName,
                                           "Exploratory pointer and tool checks", true);
    qWarning("Exploration: document created");
    const auto previousPages = settings->value("Teaching/PaperInkPages", true);
    const QDir output(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir());
    auto send = [view](QEvent::Type type, QPointF p, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, p, view->viewport()->mapToGlobal(p.toPoint()), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &event);
    };
    auto pointsClose = [](QPointF actual, QPointF expected, qreal tolerance = 2.5) {
        return QLineF(actual, expected).length() <= tolerance;
    };
    auto shapeAt = [view](UBGraphicsSvgItem *item, QPointF local) {
        return view->mapFromScene(item->mapToScene(local));
    };
    const QByteArray square = "<svg xmlns='http://www.w3.org/2000/svg' width='36' height='36'><rect width='36' height='36' fill='#147d92'/></svg>";
    int page = 0;
    for (bool pages : {false, true}) {
        settings->setValue("Teaching/PaperInkPages", pages);
        if (auto paper = window->findChild<UBPaperInk*>()) paper->applyPreferences();
        QApplication::processEvents();
        for (qreal zoom : {0.7, 1.0, 1.7}) {
            qWarning().noquote() << "Exploration: page" << page << "Pages" << pages << "zoom" << zoom;
            if (page > 0) manager->createDocumentSceneAt(doc, page, true);
            board->setActiveDocumentScene(doc, page);
            qWarning("Exploration: active scene set");
            auto scene = board->activeScene();
            board->zoom(zoom / board->currentZoom(), view->mapToScene(view->viewport()->rect().center()));
            QApplication::processEvents();
            const QString context = QString("Pages=%1, zoom=%2, page=%3").arg(pages).arg(zoom).arg(page);
            if (auto palette=board->controlContainer()->findChild<UBZoomPalette*>();
                palette && palette->isVisible()) {
                auto tools = window->findChild<QWidget*>("paperDrawingTools");
                if (!tools || QRect(tools->mapToGlobal(QPoint()), tools->size())
                                  .intersects(QRect(palette->mapToGlobal(QPoint()), palette->size())))
                    return fail("Zoom control overlaps the drawing toolbar: " + context);
            }
            window->actionSelector->trigger();
            auto item = scene->addSvg(QUrl(), view->mapToScene(QPoint(230, 170)), square);
            if (!item) return fail("Could not add draggable object: " + context);
            scene->clearSelection();
            const QPointF start = shapeAt(item, item->boundingRect().center());
            const QPointF end = start + QPointF(60, 35);
            const QPointF initial = item->pos();
            const int undoBeforeMove = UBApplication::undoStack->index();
            qWarning("Exploration: dragging object");
            send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
            qWarning("Exploration: object pressed");
            send(QEvent::MouseMove, start + QPointF(30, 17), Qt::NoButton, Qt::LeftButton);
            qWarning("Exploration: object moved halfway");
            send(QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
            qWarning("Exploration: object moved to end");
            send(QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
            qWarning("Exploration: object released");
            const QPointF moved = item->pos();
            const QPointF expected = initial + view->mapToScene(end.toPoint()) - view->mapToScene(start.toPoint());
            if (!pointsClose(moved, expected) || !pointsClose(shapeAt(item, item->boundingRect().center()), end)
                || UBApplication::undoStack->index() <= undoBeforeMove)
                return fail("Selected object did not follow the drag or record Undo: " + context);
            UBApplication::undoStack->undo();
            if (!pointsClose(item->pos(), initial)) return fail("Object move Undo missed its origin: " + context);
            UBApplication::undoStack->redo();
            qWarning("Exploration: object move and history checked");
            if (!pointsClose(item->pos(), moved)) return fail("Object move Redo missed its destination: " + context);

            auto shapes = window->findChild<QAction*>("actionTeachingShapes");
            if (!shapes) return fail("Shape tool missing");
            shapes->trigger();
            auto bar = window->findChild<QToolBar*>("lessonShapeToolbar");
            auto choice = bar ? bar->findChild<QAction*>("lessonShape0") : nullptr;
            if (!choice) return fail("Rectangle choice missing");
            choice->trigger();
            qWarning("Exploration: drawing rectangle");
            const QPointF topLeft(375, 120), bottomRight(475, 205);
            const QPointF sceneSize = view->mapToScene(bottomRight.toPoint())
                                      - view->mapToScene(topLeft.toPoint());
            send(QEvent::MouseButtonPress, topLeft, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, bottomRight, Qt::NoButton, Qt::LeftButton);
            QGraphicsPathItem *preview = nullptr;
            for (auto candidate : scene->items())
                if (auto path = dynamic_cast<QGraphicsPathItem*>(candidate); path && path->zValue() == 1900000)
                    preview = path;
            if (!preview || !pointsClose(view->mapFromScene(preview->path().boundingRect().topLeft()), topLeft)
                         || !pointsClose(view->mapFromScene(preview->path().boundingRect().bottomRight()), bottomRight))
                return fail("Shape preview is offset from the drag: " + context);
            if (pages && zoom == 1.0)
                window->grab().save(output.filePath("explore-shape-preview-window.png"));
            const int undoBeforeShape = UBApplication::undoStack->index();
            send(QEvent::MouseButtonRelease, bottomRight, Qt::LeftButton, Qt::NoButton);
            UBGraphicsSvgItem *shape = nullptr;
            for (auto candidate : scene->selectedItems())
                if (auto svg = dynamic_cast<UBGraphicsSvgItem*>(candidate); svg && svg->isTeachingShape()) shape = svg;
            if (!shape || !pointsClose(shapeAt(shape, QPointF(12,12)), topLeft)
                       || !pointsClose(shapeAt(shape, QPointF(12,12) + sceneSize), bottomRight)
                       || UBApplication::undoStack->index() <= undoBeforeShape) {
                window->grab().save(output.filePath("explore-shape-failure-window.png"));
                return fail(QString("Drawn rectangle placement or Undo is wrong: %1, shape=%2, top=%3, bottom=%4, undo=%5/%6")
                    .arg(context).arg(shape != nullptr)
                    .arg(shape ? QString("%1,%2").arg(shapeAt(shape,QPointF(12,12)).x()).arg(shapeAt(shape,QPointF(12,12)).y()) : "missing")
                    .arg(shape ? QString("%1,%2").arg(shapeAt(shape,QPointF(12,12) + sceneSize).x()).arg(shapeAt(shape,QPointF(12,12) + sceneSize).y()) : "missing")
                    .arg(UBApplication::undoStack->index()).arg(undoBeforeShape));
            }
            UBApplication::undoStack->undo();
            if (shape->scene() == scene) return fail("Shape Undo left the object on the page: " + context);
            UBApplication::undoStack->redo();
            qWarning("Exploration: rectangle and history checked");
            if (shape->scene() != scene || !pointsClose(shapeAt(shape, QPointF(12,12)), topLeft))
                return fail("Shape Redo moved the object: " + context);

            window->actionText->trigger();
            qWarning("Exploration: drawing text");
            const QPointF textStart(375, 275), textEnd(490, 345);
            send(QEvent::MouseButtonPress, textStart, Qt::LeftButton, Qt::LeftButton);
            QRubberBand *pendingTextBand = nullptr;
            for (auto band : view->findChildren<QRubberBand*>())
                if (band->isVisible()) pendingTextBand = band;
            if (!pendingTextBand) return fail("Text drag preview did not open: " + context);
            const QRect initialTextBand = pendingTextBand->geometry();
            send(QEvent::MouseMove, textStart + QPointF(2, 0), Qt::NoButton, Qt::LeftButton);
            if (pendingTextBand->geometry() != initialTextBand)
                return fail("Text drag began below the pixel threshold: " + context);
            send(QEvent::MouseMove, textStart + QPointF(QApplication::startDragDistance() + 3, 0),
                 Qt::NoButton, Qt::LeftButton);
            if (pendingTextBand->geometry().width() <= initialTextBand.width())
                return fail("Text drag missed the pixel threshold: " + context);
            send(QEvent::MouseMove, textEnd, Qt::NoButton, Qt::LeftButton);
            QRubberBand *textBand = nullptr;
            for (auto band : view->findChildren<QRubberBand*>()) if (band->isVisible()) textBand = band;
            if (!textBand || !pointsClose(textBand->mapToGlobal(QPoint()),
                                    view->viewport()->mapToGlobal(textStart.toPoint())))
                return fail("Text preview starts away from the pointer: " + context);
            if (pages && zoom == 1.0)
                window->grab().save(output.filePath("explore-text-preview-window.png"));
            send(QEvent::MouseButtonRelease, textEnd, Qt::LeftButton, Qt::NoButton);
            UBGraphicsTextItem *textItem = nullptr;
            for (auto candidate : scene->items())
                if (auto t = dynamic_cast<UBGraphicsTextItem*>(candidate)) textItem = t;
            if (!textItem || !pointsClose(view->mapFromScene(textItem->scenePos()), textStart))
                return fail("Text box starts away from the pointer: " + context);
            textItem->setPlainText("Classroom note");
            scene->clearFocus(); window->actionSelector->trigger();
            qWarning("Exploration: text checked");

            const int beforeCancel = UBApplication::undoStack->index();
            choice->trigger();
            send(QEvent::MouseButtonPress, QPointF(525,275), Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseMove, QPointF(625,345), Qt::NoButton, Qt::LeftButton);
            window->actionPen->trigger();
            qWarning("Exploration: tool switched");
            send(QEvent::MouseButtonRelease, QPointF(625,345), Qt::LeftButton, Qt::NoButton);
            bool previewLeft = false;
            for (auto candidate : scene->items())
                if (auto path = dynamic_cast<QGraphicsPathItem*>(candidate); path && path->zValue() == 1900000)
                    previewLeft = true;
            if (previewLeft || UBApplication::undoStack->index() != beforeCancel)
                return fail("Switching tools left a shape preview or changed Undo: " + context);

            manager->persistDocumentScene(doc, scene, page, true, true);
            qWarning("Exploration: scene saved");
            auto reopened = UBSvgSubsetAdaptor::loadScene(doc, page);
            qWarning("Exploration: scene reloaded");
            bool savedMoved = false, savedShape = false;
            QStringList reopenedSvgs;
            for (auto candidate : reopened->items()) if (auto svg = dynamic_cast<UBGraphicsSvgItem*>(candidate)) {
                const QPointF origin = svg->mapToScene(QPointF(0,0));
                reopenedSvgs << QString("uuid=%1 origin=%2,%3 shape=%4")
                    .arg(svg->uuid().toString()).arg(origin.x()).arg(origin.y()).arg(svg->isTeachingShape());
                if (svg->uuid() == item->uuid()) savedMoved = pointsClose(origin, item->mapToScene(QPointF(0,0)));
                if (svg->uuid() == shape->uuid()) savedShape = pointsClose(origin, shape->mapToScene(QPointF(0,0)));
            }
            if (!savedMoved || !savedShape)
                return fail(QString("Saved objects reopened at different positions: %1, moved=%2 (%3, %4,%5), shape=%6 (%7, %8,%9), reopened=[%10]")
                    .arg(context).arg(savedMoved).arg(item->uuid().toString()).arg(moved.x()).arg(moved.y())
                    .arg(savedShape).arg(shape->uuid().toString()).arg(shape->pos().x()).arg(shape->pos().y())
                    .arg(reopenedSvgs.join("; ")));
            if (pages && zoom == 1.0)
                window->grab().save(output.filePath("explore-saved-objects-window.png"));
            if (pages && zoom == 1.7) {
                const qreal beforeZoomClick = board->currentZoom();
                window->actionZoomIn->trigger();
                send(QEvent::MouseButtonPress, QPointF(690,180), Qt::LeftButton, Qt::LeftButton);
                send(QEvent::MouseButtonRelease, QPointF(690,180), Qt::LeftButton, Qt::NoButton);
                const qreal afterZoomClick = board->currentZoom();
                if (afterZoomClick <= beforeZoomClick + 0.01)
                    return fail("Zoom tool click did not change zoom");
                window->actionSelector->trigger();
                for (const auto &kind : {"derivative", "quotient"}) {
                    auto insert = window->findChild<QAction*>(QString("insertFormula-%1").arg(kind));
                    if (!insert) return fail(QString("Missing %1 function tool").arg(kind));
                    insert->trigger();
                    UBGraphicsSvgItem *formula = nullptr;
                    for (auto candidate : scene->selectedItems())
                        if (auto svg = dynamic_cast<UBGraphicsSvgItem*>(candidate)) {
                            UBMathFormula::State state;
                            if (UBMathFormula::read(svg->fileData(), &state) && state.kind == kind) formula = svg;
                        }
                    if (!formula) return fail(QString("%1 formula was not inserted").arg(kind));
                    QRectF safe = view->viewport()->rect().adjusted(10,10,-10,-10);
                    const QRectF bounds = view->viewportTransform().mapRect(formula->sceneBoundingRect());
                    if (!safe.contains(bounds))
                        return fail(QString("%1 formula extends outside the visible lesson").arg(kind));
                    scene->clearSelection();
                    send(QEvent::MouseButtonPress, QPointF(690,300), Qt::LeftButton, Qt::LeftButton);
                    send(QEvent::MouseButtonRelease, QPointF(690,300), Qt::LeftButton, Qt::NoButton);
                    if (qAbs(board->currentZoom() - afterZoomClick) > 0.001)
                        return fail(QString("Selecting after %1 insertion unexpectedly changed zoom").arg(kind));
                    window->grab().save(output.filePath(QString("explore-%1-after-zoom-window.png").arg(kind)));
                }
            }
            ++page;
        }
    }
    settings->setValue("Teaching/PaperInkPages", previousPages); settings->save();
    if (auto paper = window->findChild<UBPaperInk*>()) paper->applyPreferences();
    window->setProperty("exploratoryInteractionsChecked", true);
    return true;
}

bool checkWindowAndToolbar(QString *error)
{
    auto window = UBApplication::mainWindow;
    auto toolbar = window->boardToolBar;
    auto hasLeadingDivider = [toolbar] {
        for (auto action : toolbar->actions())
            if (action->isVisible()) return action->isSeparator();
        return true;
    };
    if (hasLeadingDivider()) { *error = "Stray dividers precede Stylus"; return false; }
    // Exercise the same reorder/apply path that previously stranded separators.
    auto customize = window->findChild<QAction*>("actionTeachingCustomize");
    auto wrapper = window->findChild<QWidgetAction*>("teaching-presentation-actionMenu");
    if (!customize || toolbar->actions().contains(customize) || !wrapper || !wrapper->menu() || !wrapper->menu()->actions().contains(customize)) {
        *error = "Customization must be in the application menu, not the toolbar"; return false;
    }
    for (bool restore : {false, true}) {
        bool reordered = false;
        QTimer::singleShot(0, window, [&] {
            auto dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            auto tabs = dialog ? dialog->findChild<QTabWidget*>() : nullptr;
            auto list = dialog ? dialog->findChild<QListWidget*>("workspaceToolbarPreview") : nullptr;
            if (list && list->count() > 1) {
                auto item = list->takeItem(restore ? list->count() - 1 : 0);
                list->insertItem(restore ? 0 : list->count(), item);
                reordered = true;
            }
            if (dialog) dialog->accept();
        });
        customize->trigger();
        if (!reordered || hasLeadingDivider()) { *error = "Toolbar reorder restored leading dividers"; return false; }
    }
    window->setProperty("toolbarLayoutChecked", true);
#ifdef Q_OS_WIN
    const HWND handle = reinterpret_cast<HWND>(window->winId());
    auto hasChrome = [window, handle] {
        const LONG_PTR expected = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
        const auto style = GetWindowLongPtr(handle, GWL_STYLE);
        const HMENU menu = GetSystemMenu(handle, FALSE);
        const UINT closeState = menu ? GetMenuState(menu, SC_CLOSE, MF_BYCOMMAND) : UINT(-1);
        return !window->isFullScreen() && !(window->windowFlags() & Qt::FramelessWindowHint)
            && (style & expected) == expected && closeState != UINT(-1)
            && !(closeState & (MF_DISABLED | MF_GRAYED));
    };
    if (!hasChrome() || !window->isMaximized()) {
        window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("paper-startup-window.png"));
        *error=QString("Windows startup state: chrome=%1 maximized=%2 fullScreen=%3 flags=%4 style=%5 size=%6x%7 min=%8x%9")
            .arg(hasChrome()).arg(window->isMaximized()).arg(window->isFullScreen()).arg(qulonglong(window->windowFlags()),0,16).arg(qulonglong(GetWindowLongPtr(handle,GWL_STYLE)),0,16)
            .arg(window->width()).arg(window->height()).arg(window->minimumWidth()).arg(window->minimumHeight());return false;
    }
    window->showMinimized(); QApplication::processEvents();
    if (!IsIconic(handle)) { *error = "Native minimize failed"; return false; }
    window->showNormal(); QApplication::processEvents();
    if (IsIconic(handle) || IsZoomed(handle) || !hasChrome()) { *error = "Native restore failed"; return false; }
    window->showMaximized(); QApplication::processEvents();
    UBApplication::applicationController->showDocument();
    UBApplication::applicationController->showBoard();
    QApplication::processEvents();
    if (!IsZoomed(handle) || !hasChrome()) { *error = "Mode switching lost the native window controls"; return false; }
    window->setProperty("windowChromeChecked", true);
    const auto frame = window->frameGeometry().intersected(window->screen()->geometry());
    window->screen()->grabWindow(0, frame.x(), frame.y(), frame.width(), frame.height())
        .save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("window-chrome-window.png"));
#endif
    return true;
}

bool checkPaperInk(QString *error)
{
    auto fail=[error](const QString &s){*error=s;return false;};
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;
    auto paper=window->findChild<UBPaperInk*>();auto dock=window->findChild<QFrame*>("paperDrawingTools");
    auto header=window->findChild<QFrame*>("paperTopBar");auto pages=window->findChild<QListWidget*>("paperPageList");
    if(!paper||!dock||!header||!pages||window->boardToolBar->height()>1)return fail("Paper and ink shell is missing or legacy ribbon remains");
    QSet<QString> toolNames;
    for(auto button:dock->findChildren<QToolButton*>(QString(),Qt::FindDirectChildrenOnly)){
        const QString name=button->objectName();
        if(toolNames.contains(name))return fail("Repeated paper toolbar action: "+name);
        toolNames.insert(name);
    }
    auto pen=dock->findChild<QToolButton*>("paper-actionPen");auto shape=dock->findChild<QToolButton*>("paper-actionTeachingShapes");auto cover=dock->findChild<QToolButton*>("paper-actionLessonCover");
    if(!pen||!shape||!cover||dock->findChild<QToolButton*>("paperMore"))return fail("Pen toolbar is missing tools or still contains More");
    auto settingsButton=header->findChild<QToolButton*>("paperMenu");
    if (!settingsButton || dock->parentWidget() != header || !header->rect().contains(dock->geometry())
        || qAbs(pen->mapToGlobal(pen->rect().center()).y()
                - settingsButton->mapToGlobal(settingsButton->rect().center()).y()) > 2)
        return fail("Drawing tools and lesson navigation are not on the same row");

    auto settingsMenu=settingsButton?settingsButton->menu():nullptr;
    auto pageMenu=settingsMenu?settingsMenu->findChild<QMenu*>("paperPageMenu"):nullptr;
    auto workspaceMenu=settingsMenu?settingsMenu->findChild<QMenu*>("paperWorkspaceMenu"):nullptr;
    auto viewMenu=settingsMenu?settingsMenu->findChild<QMenu*>("paperViewMenu"):nullptr;
    auto versionsMenu=settingsMenu?settingsMenu->findChild<QMenu*>("paperDocumentsMenu"):nullptr;
    if(!settingsMenu||!pageMenu||!workspaceMenu||!viewMenu||!versionsMenu||settingsButton->icon().isNull()||settingsButton->toolTip()!=QObject::tr("Settings & more"))return fail("Categorized settings menu or cog is missing");
    if(!workspaceMenu->actions().contains(window->actionPreferences)||!workspaceMenu->actions().contains(window->findChild<QAction*>("actionTeachingCustomize"))||!versionsMenu->actions().contains(window->findChild<QAction*>("actionLessonSaveVersion")))return fail("Moved workspace and version commands are missing");
    for(auto submenu:settingsMenu->findChildren<QMenu*>())for(auto action:submenu->actions())if(QList<QAction*>{window->actionPlay,window->actionCapture,window->actionVirtualKeyboard,window->actionSnap}.contains(action))return fail("Optional tools remain in Settings instead of Customize Workspace");
    if(pageMenu->actions().size()<2||!pageMenu->actions().at(pageMenu->actions().size()-2)->isSeparator()||pageMenu->actions().last()!=window->actionClearPage)return fail("Clear Page is not separated in Page & paper");
    for(const auto &id:{"paperLesson","paperGraphDesk"}){auto action=header->findChild<QAction*>(id);if(!action||action->icon().isNull())return fail("Lesson or GraphDesk navigation icon is missing");}
    if(header->findChildren<QLabel*>().size()!=1)return fail("Document title remains in the top toolbar");
    auto library=settingsMenu->findChild<QAction*>("paperLibrary");
    if(!library)return fail("Library command was lost while moving menus");
    const bool libraryShown=library->isChecked();library->trigger();paper->sync();
    if(library->isChecked()==libraryShown)return fail("Moved Library command does not toggle");
    library->trigger();paper->sync();
    if(window->findChild<QAction*>("actionLessonSaveVersion")->text()!=QObject::tr("Create saved version…"))return fail("Saved version label is unclear");
    auto view = board->controlView();
    auto viewport = view->viewport();
    const auto canvasMouse = [viewport](QEvent::Type type, QPoint point, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, point, viewport->mapToGlobal(point), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(viewport, &event);
    };
    const auto canvasClick = [&canvasMouse](QPoint point) {
        canvasMouse(QEvent::MouseButtonPress, point, Qt::LeftButton, Qt::LeftButton);
        canvasMouse(QEvent::MouseButtonRelease, point, Qt::LeftButton, Qt::NoButton);
    };
    const auto sceneCenter = [view, viewport] {
        const QPointF center(viewport->width() / 2.0, viewport->height() / 2.0);
        return view->viewportTransform().inverted().map(center);
    };
    board->zoomRestore();
    window->actionZoomIn->trigger();
    const QPoint nearCenter = viewport->rect().center() + QPoint(30, 20);
    canvasClick(nearCenter);
    canvasClick(nearCenter);
    const auto centerBeforeDrag = sceneCenter();
    window->actionHand->trigger();
    canvasMouse(QEvent::MouseButtonPress, nearCenter, Qt::LeftButton, Qt::LeftButton);
    canvasMouse(QEvent::MouseMove, nearCenter + QPoint(105, -85), Qt::NoButton, Qt::LeftButton);
    canvasMouse(QEvent::MouseButtonRelease, nearCenter + QPoint(105, -85), Qt::LeftButton, Qt::NoButton);
    const qreal zoomBeforeOptions = board->currentZoom();
    const qreal scaleBeforeOptions = view->transform().m11();
    const QPointF centerBeforeOptions = sceneCenter();
    if (zoomBeforeOptions <= 1 || QLineF(centerBeforeDrag, centerBeforeOptions).length() < 10)
        return fail("Zooming and dragging with Hand did not set up a panned lesson");
    const auto perspectivePreserved = [&] {
        return qFuzzyCompare(board->currentZoom(), zoomBeforeOptions)
            && qFuzzyCompare(view->transform().m11(), scaleBeforeOptions)
            && QLineF(centerBeforeOptions, sceneCenter()).length() * scaleBeforeOptions <= 4;
    };
    pen->click();
    QApplication::processEvents();
    QApplication::processEvents();
    auto panel = window->findChild<QFrame*>("paperToolOptions");
    if (!perspectivePreserved())
        return fail(QString("Opening Pen options changed the view after a Hand drag: zoom %1 to %2, scale %3 to %4, center shift %5 px")
                    .arg(zoomBeforeOptions).arg(board->currentZoom()).arg(scaleBeforeOptions).arg(view->transform().m11())
                    .arg(QLineF(centerBeforeOptions, sceneCenter()).length() * scaleBeforeOptions));
    if(!panel||panel->isHidden()||!dock->isVisible()||header->height()>66||header->width()<window->width()-12)return fail("Paper pen controls or compact header are not visible");
    const int penOptionsHeight = panel->height();
    auto docs=window->findChild<QToolButton*>("paperDocuments");
    if(!docs||!docs->isVisible()||docs->text()!=QObject::tr("Documents"))return fail("Documents is not visible in the header");
    auto aboveCanvas = [board, window](QWidget *widget) {
        return window->menuWidget()->isAncestorOf(widget)
            && widget->mapToGlobal(widget->rect().bottomLeft()).y()
                < board->controlView()->viewport()->mapToGlobal(QPoint()).y();
    };
    if (!aboveCanvas(dock) || !aboveCanvas(panel)
        || board->controlView()->findChild<QWidget*>("paperDock")
        || board->controlView()->findChild<QWidget*>("paperPenPanel"))
        return fail("Drawing tools or pen options cover the lesson canvas");
    if (dock->findChild<QToolButton*>("paper-actionTeachingDash"))
        return fail("Dashed Line still has a separate toolbar button");
    pen->click();paper->sync();QApplication::processEvents();
    QApplication::processEvents();
    if(!panel->isHidden()||UBDrawingController::drawingController()->stylusTool()!=UBStylusTool::Pen)return fail("Closing the options changed the pen or layout reopened them");
    if (!perspectivePreserved())
        return fail("Closing Pen options changed the visible zoom or center");
    pen->click();QApplication::processEvents();if(panel->isHidden())return fail("Active Pen cannot reopen its options");
    auto lineButton=dock->findChild<QToolButton*>("paper-actionLine");
    if(!lineButton)return fail("Combined line tool unavailable");
    window->actionLine->trigger();lineButton->click();
    QMouseEvent doubleClick(QEvent::MouseButtonDblClick,QPointF(lineButton->rect().center()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(lineButton,&doubleClick);
    if(!UBSettings::settings()->value("Teaching/DashedLines").toBool()||lineButton->text()!=QObject::tr("Dashed"))return fail("Line double-click did not immediately select dashed mode");
    QMouseEvent release(QEvent::MouseButtonRelease,QPointF(lineButton->rect().center()),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(lineButton,&release);
    lineButton->click();if(!UBSettings::settings()->value("Teaching/DashedLines").toBool())return fail("Selecting combined Line forgot the dashed style");
    QApplication::sendEvent(lineButton,&doubleClick);QApplication::sendEvent(lineButton,&release);
    if(UBSettings::settings()->value("Teaching/DashedLines").toBool())return fail("Line double-click could not return to solid mode");
    window->actionSelector->trigger();pen->click();
    auto dc=UBDrawingController::drawingController();const int old=dc->currentToolColorIndex();
    auto colour=panel->findChild<QToolButton*>("paperColour8");if(!colour)return fail("Paper colour swatches unavailable");colour->click();
    if(dc->currentToolColorIndex()!=8)return fail("Paper swatch did not select the native pen colour");dc->setColorIndex(old);
    panel->findChild<QToolButton*>("paperWidth2")->click();if(dc->currentToolWidthIndex()!=2)return fail("Paper stroke width did not update");
    auto settings = UBSettings::settings();
    const bool dark = settings->isDarkBackground();
    const QColor custom("#5c367b");
    const int editedSlot = 8;
    auto editSwatch = [colour, custom](bool accept) {
        bool opened = false;
        QTimer answer;
        answer.setSingleShot(true);
        QObject::connect(&answer, &QTimer::timeout, [&] {
            auto dialog = qobject_cast<QColorDialog*>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "paperPaletteColourDialog")
                return;
            opened = true;
            dialog->setCurrentColor(custom);
            accept ? dialog->accept() : dialog->reject();
        });
        answer.start(0);
        const QPoint position = colour->rect().center();
        QContextMenuEvent rightClick(QContextMenuEvent::Mouse, position, colour->mapToGlobal(position));
        QApplication::sendEvent(colour, &rightClick);
        return opened;
    };
    for (bool marker : {false, true}) {
        auto tool = marker ? dock->findChild<QToolButton*>("paper-actionMarker") : pen;
        if (marker)
            tool->click();
        const auto original = marker ? settings->markerColors(dark) : settings->penColors(dark);
        const auto other = marker ? settings->penColors(dark) : settings->markerColors(dark);
        const auto opposite = marker ? settings->markerColors(!dark) : settings->penColors(!dark);
        const auto activeTool = dc->stylusTool();
        const auto activeColour = dc->currentToolColorIndex();
        const auto undo = UBApplication::undoStack->index();
        const bool cancelled = editSwatch(false);
        const auto afterCancel = marker ? settings->markerColors(dark) : settings->penColors(dark);
        const bool accepted = editSwatch(true);
        const auto afterEdit = marker ? settings->markerColors(dark) : settings->penColors(dark);
        const auto afterOther = marker ? settings->penColors(dark) : settings->markerColors(dark);
        const auto afterOpposite = marker ? settings->markerColors(!dark) : settings->penColors(!dark);
        auto expected = original;
        expected[editedSlot] = custom;
        expected[editedSlot].setAlphaF(original.at(editedSlot).alphaF());
        if (marker)
            dc->setMarkerColor(dark, original.at(editedSlot), editedSlot);
        else
            dc->setPenColor(dark, original.at(editedSlot), editedSlot);
        settings->save();
        if (!cancelled || !accepted || afterCancel != original || afterEdit != expected
            || afterOther != other || afterOpposite != opposite || dc->stylusTool() != activeTool
            || dc->currentToolColorIndex() != activeColour || UBApplication::undoStack->index() != undo)
            return fail("Right-click editing did not preserve the other palettes, current tool or lesson");
    }
    shape->click();QApplication::processEvents();paper->sync();QApplication::processEvents();auto shapeBar=window->findChild<QToolBar*>("lessonShapeToolbar");
    if (!shapeBar || shapeBar->height() != penOptionsHeight || !shapeBar->isVisible() || !panel->isHidden() || !aboveCanvas(shapeBar))
        return fail("Shape controls are not docked above the canvas");
    if (!perspectivePreserved())
        return fail("Opening Shapes changed the visible zoom or center");
    window->findChild<QAction*>("actionTeachingShapes")->trigger();cover->click();QApplication::processEvents();paper->sync();QApplication::processEvents();
    auto coverBar=window->findChild<QToolBar*>("lessonCoverToolbar");
    if (!coverBar || !coverBar->isVisible() || !aboveCanvas(coverBar)
        || coverBar->findChild<QAction*>("lessonCoverClose"))
        return fail("Cover controls are not docked above the canvas or still have a Close button");
    if (!perspectivePreserved())
        return fail("Opening Cover changed the visible zoom or center");
    if (coverBar->height() != penOptionsHeight)
        return fail("Cover and Pen sub-toolbars have different heights");
    cover->click();
    if (!coverBar->isHidden() || cover->isChecked())
        return fail("Clicking Cover again did not close the sub-toolbar");
    auto percent = header->findChild<QToolButton*>("paperZoomPercent");
    if (!percent || percent->text() != QString::number(qRound(board->currentZoom()*100)) + "%")
        return fail("Incorrect toolbar zoom percentage");
    window->actionPen->trigger();
    view->setFocus();
    QApplication::processEvents();
    const auto beforePan = sceneCenter();
    const auto beforeSpace = board->activeScene();
    const auto beforeInk = UBApplication::undoStack->index();
    QKeyEvent spaceDown(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
    QKeyEvent spaceUp(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
    QApplication::sendEvent(view, &spaceDown);
    canvasMouse(QEvent::MouseButtonPress, nearCenter, Qt::LeftButton, Qt::LeftButton);
    canvasMouse(QEvent::MouseMove, nearCenter - QPoint(60,-50), Qt::NoButton, Qt::LeftButton);
    canvasMouse(QEvent::MouseButtonRelease, nearCenter - QPoint(60,-50), Qt::LeftButton, Qt::NoButton);
    QApplication::sendEvent(view, &spaceUp);
    if (board->activeScene() != beforeSpace || dc->stylusTool() != UBStylusTool::Pen
        || QLineF(beforePan, sceneCenter()).length() < 5 || beforeInk != UBApplication::undoStack->index())
        return fail("Space pan did not preserve the lesson, ink or Pen tool");
    percent->click();
    if(percent->text() != "100%")return fail("Toolbar zoom reset failed");
    pen->click();QApplication::processEvents();
    if(!board->selectedDocument()||pages->count()!=board->selectedDocument()->pageCount())return fail("Paper page list does not match the lesson");
    const int beforePages=board->selectedDocument()->pageCount();
    auto add=window->findChild<QToolButton*>("paper-actionNewPage");if(!add)return fail("Paper add-page control unavailable");add->click();QApplication::processEvents();
    if(board->selectedDocument()->pageCount()!=beforePages+1)return fail("Paper add-page did not create a lesson page");
    const auto lastScene=board->activeScene();
    pages->itemClicked(pages->item(0));QApplication::processEvents();
    if(board->activeSceneIndex()!=0||board->activeScene()==lastScene)return fail("Paper page thumbnail did not load the selected page");
    pen->click();QApplication::processEvents();
    const auto path=QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("paper-ink-window.png");window->grab().save(path);
    const auto previousZoomIn = settings->value("Teaching/Bottom/actionZoomIn", false);
    const auto previousZoomOut = settings->value("Teaching/Bottom/actionZoomOut", false);
    settings->setValue("Teaching/Bottom/actionZoomIn", true);
    settings->setValue("Teaching/Bottom/actionZoomOut", true);
    paper->rebuild();
    QApplication::processEvents();
    auto zoomIn = dock->findChild<QToolButton*>("paper-actionZoomIn");
    auto zoomOut = dock->findChild<QToolButton*>("paper-actionZoomOut");
    if (!zoomIn || !zoomOut || zoomIn->text() != QObject::tr("Zoom In") || zoomOut->text() != QObject::tr("Zoom Out"))
        return fail("Zoom In and Zoom Out are not separate configurable buttons");
    zoomIn->click();
    if (!zoomIn->isChecked() || zoomOut->isChecked() || dc->stylusTool() != UBStylusTool::ZoomIn)
        return fail("Zoom In did not select its own tool");
    const auto zoomPosition = zoomIn->rect().center();
    QMouseEvent zoomDouble(QEvent::MouseButtonDblClick,zoomPosition,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent zoomRelease(QEvent::MouseButtonRelease,zoomPosition,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(zoomIn, &zoomDouble);
    QApplication::sendEvent(zoomIn, &zoomRelease);
    if (zoomOut->isChecked() || dc->stylusTool() == UBStylusTool::ZoomOut)
        return fail("Double-clicking Zoom In still switches direction");
    window->actionZoomIn->trigger();
    canvasClick(viewport->rect().center());
    const auto zoomed = board->currentZoom();
    zoomOut->click();
    if (!zoomOut->isChecked() || zoomIn->isChecked() || dc->stylusTool() != UBStylusTool::ZoomOut)
        return fail("Zoom Out did not select its own tool");
    canvasClick(viewport->rect().center());
    if (board->currentZoom() >= zoomed)
        return fail("Zoom Out did not zoom the lesson out");
    zoomOut->click();
    if (zoomOut->isChecked() || dc->stylusTool() != UBStylusTool::Selector)
        return fail("Clicking the active Zoom Out button did not return to Select");
    board->zoomRestore();
    settings->setValue("Teaching/Bottom/actionZoomIn", previousZoomIn);
    settings->setValue("Teaching/Bottom/actionZoomOut", previousZoomOut);
    paper->rebuild();
    window->actionPen->trigger();
    const auto handVisibility=settings->value("Teaching/Bottom/actionHand"),handOrder=settings->value("Teaching/BottomOrder");
    auto orderWithHand=handOrder.toStringList();if(orderWithHand.isEmpty())orderWithHand=UBPaperInk::defaultTools();
    if(!orderWithHand.contains("actionHand"))orderWithHand<<"actionHand";
    settings->setValue("Teaching/BottomOrder",orderWithHand);settings->setValue("Teaching/Bottom/actionHand",true);paper->rebuild();
    if(!dock->findChild<QToolButton*>("paper-actionHand")||dock->findChild<QToolButton*>("paperMore"))return fail("Optional Hand cannot be added without restoring More");
    settings->setValue("Teaching/Bottom/actionHand",handVisibility);settings->setValue("Teaching/BottomOrder",handOrder);
    paper->rebuild();
    const auto savedOrder=settings->value("Teaching/BottomOrder");bool cancelled=false;
    QTimer::singleShot(0,window,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());auto preview=dialog?dialog->findChild<QListWidget*>("workspaceToolbarPreview"):nullptr;
        if(preview&&preview->count()){
            QSet<QString> availableIds;for(auto list:dialog->findChildren<QListWidget*>())for(int i=0;i<list->count();++i)availableIds.insert(list->item(i)->data(Qt::UserRole).toString());
            for(const auto &id:{"actionPlay","actionCapture","actionVirtualKeyboard","actionSnap","actionZoomOut"})if(!availableIds.contains(id)){dialog->reject();return;}
            if(dialog->findChild<QPushButton*>("workspaceRemove")->text()!=QObject::tr("Remove from toolbar")){dialog->reject();return;}
            preview->item(0)->setSelected(true);dialog->findChild<QPushButton*>("workspaceRemove")->click();cancelled=true;dialog->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("workspace-customize-window.png"));}if(dialog)dialog->reject();});
    window->findChild<QAction*>("actionTeachingCustomize")->trigger();if(!cancelled||settings->value("Teaching/BottomOrder")!=savedOrder)return fail("Cancel changed the saved workspace arrangement");
    const QString eraseAllId = "actionPaperEraseAll";
    const QString eraseAllKey = "Teaching/Bottom/" + eraseAllId;
    const auto savedEraseAll = settings->value(eraseAllKey, true);
    auto changeEraseAllVisibility = [&](bool show) {
        bool moved = false;
        QTimer::singleShot(0, window, [&] {
            auto dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            auto from = dialog->findChild<QListWidget*>(show ? "workspaceAvailableTools" : "workspaceToolbarPreview");
            auto move = dialog->findChild<QPushButton*>(show ? "workspaceAdd" : "workspaceRemove");
            if (from && move)
            {
                for (int i = 0; i < from->count(); ++i)
                {
                    if (from->item(i)->data(Qt::UserRole).toString() == eraseAllId)
                    {
                        from->item(i)->setSelected(true);
                        move->click();
                        moved = true;
                        break;
                    }
                }
            }
            dialog->accept();
        });
        window->findChild<QAction*>("actionTeachingCustomize")->trigger();
        const bool present = dock->findChild<QToolButton*>("paper-" + eraseAllId) != nullptr;
        return moved && present == show && settings->value(eraseAllKey).toBool() == show;
    };
    const bool removedEraseAll = changeEraseAllVisibility(false);
    const bool restoredEraseAll = changeEraseAllVisibility(true);
    settings->setValue(eraseAllKey, savedEraseAll);
    settings->setValue("Teaching/BottomOrder", savedOrder);
    settings->save();
    paper->applyPreferences();
    if (!removedEraseAll || !restoredEraseAll)
        return fail("Customize workspace could not remove and restore Erase All");
    bool contextOpened=false;
    QTimer::singleShot(0,window,[&]{if(auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())){contextOpened=dialog->objectName()=="customizeWorkspace";dialog->reject();}});
    dock->customContextMenuRequested(QPoint(5,5));if(!contextOpened)return fail("Right-click pen toolbar customization is unavailable");
    // Simulate a narrow drawing row without changing the window mode.
    const QStringList optional={"actionHand","actionPlay","actionCapture","actionVirtualKeyboard","actionSnap","actionZoomIn"};
    QMap<QString,QVariant> visibility;
    auto crowdedOrder=UBPaperInk::defaultTools();
    for(const auto &id:optional){visibility[id]=settings->value("Teaching/Bottom/"+id);settings->setValue("Teaching/Bottom/"+id,true);if(!crowdedOrder.contains(id))crowdedOrder<<id;}
    settings->setValue("Teaching/BottomOrder", crowdedOrder);
    const int originalMaximum = dock->maximumWidth();
    dock->setMaximumWidth(320);
    paper->rebuild();
    QApplication::processEvents();
    auto overflow = settingsMenu->findChild<QMenu*>("paperToolbarOverflow");
    bool overflowWorks = overflow && overflow->menuAction()->isVisible() && !overflow->actions().isEmpty();
    for (auto tool : dock->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) {
        auto action = tool->menu() ? window->findChild<QAction*>(tool->property("paperSource").toString())
                                   : tool->defaultAction();
        if (action && overflow)
            overflowWorks = overflowWorks && (overflow->actions().contains(action) == tool->isHidden());
    }
    auto functions = window->findChild<QAction*>("actionTeachingFunctions");
    overflowWorks = overflowWorks && functions && functions->menu() && overflow->actions().contains(functions);
    dock->setMaximumWidth(originalMaximum);
    for(const auto &id:optional)settings->setValue("Teaching/Bottom/"+id,visibility[id]);
    settings->setValue("Teaching/BottomOrder",savedOrder);paper->rebuild();paper->sync();QApplication::processEvents();
    if(!overflowWorks)return fail("Crowded pen toolbar lost tools instead of exposing them in Settings overflow");
    settingsMenu->popup(settingsButton->mapToGlobal(QPoint(0,settingsButton->height())));QApplication::processEvents();
    window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("settings-toolbar-window.png"));
    settingsMenu->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("settings-menu-window.png"));settingsMenu->hide();
    window->setProperty("paperInkChecked",true);return true;
}

bool checkPenTrayTablet(QString *error)
{
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;
    auto dc=UBDrawingController::drawingController();auto settings=UBSettings::settings();
    const auto highRes=settings->boardUseHighResTabletEvent->get(),pressure=settings->boardPenPressureSensitive->get();
    settings->boardUseHighResTabletEvent->set(true);settings->boardPenPressureSensitive->set(true);
    auto restore=[&]{settings->boardUseHighResTabletEvent->set(highRes);settings->boardPenPressureSensitive->set(pressure);};
    auto fail=[&](const QString &message){restore();*error=message;return false;};
    auto doc=UBPersistenceManager::persistenceManager()->createNewDocument(UBPersistenceManager::myDocumentsName,"Stylus toolbar regression",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();
    auto view=board->controlView();auto viewport=view->viewport();
    auto paper=window->findChild<UBPaperInk*>();auto dock=window->findChild<QFrame*>("paperDrawingTools");
    auto panel=window->findChild<QFrame*>("paperToolOptions");auto pen=dock->findChild<QToolButton*>("paper-actionPen");
    window->actionSelector->trigger();pen->click();paper->sync();QApplication::processEvents();
    auto tablet=[&](QObject *receiver,QEvent::Type type,const QPoint &global,Qt::MouseButton button,Qt::MouseButtons buttons){
        auto widget=qobject_cast<QWidget*>(receiver);
        QTabletEvent event(type,QPointingDevice::primaryPointingDevice(),widget->mapFromGlobal(global),global,type==QEvent::TabletRelease?0:.8,0,0,0,0,0,Qt::NoModifier,button,buttons);
        QApplication::sendEvent(receiver,&event);
    };
    auto tap=[&](QWidget *target,bool deliveredToCanvas){const auto global=target->mapToGlobal(target->rect().center());QObject *receiver=deliveredToCanvas?viewport:target;
        tablet(receiver,QEvent::TabletPress,global,Qt::LeftButton,Qt::LeftButton);
        tablet(receiver,QEvent::TabletRelease,global,Qt::LeftButton,Qt::NoButton);QApplication::processEvents();};
    const int undo=UBApplication::undoStack->index(),items=scene->items().size();
    dc->setColorIndex(0);tap(panel->findChild<QToolButton*>("paperColour8"),true);
    if(dc->currentToolColorIndex()!=8||UBApplication::undoStack->index()!=undo||scene->items().size()!=items)return fail(QString("Stylus colour tap failed: colour=%1, undo=%2/%3, items=%4/%5, panelVisible=%6").arg(dc->currentToolColorIndex()).arg(UBApplication::undoStack->index()).arg(undo).arg(scene->items().size()).arg(items).arg(panel->isVisible()));
    tap(panel->findChild<QToolButton*>("paperColour3"),false);
    tap(panel->findChild<QToolButton*>("paperWidth2"),true);
    if(dc->currentToolColorIndex()!=3||dc->currentToolWidthIndex()!=2)return fail("Stylus cannot change colour or thickness on the pen panel");
    const QPoint colourPress=panel->findChild<QToolButton*>("paperColour5")->mapToGlobal(panel->findChild<QToolButton*>("paperColour5")->rect().center());
    const QPoint outside=viewport->mapToGlobal(QPoint(viewport->width()/2,viewport->height()/3));
    tablet(viewport,QEvent::TabletPress,colourPress,Qt::LeftButton,Qt::LeftButton);tablet(viewport,QEvent::TabletMove,outside,Qt::NoButton,Qt::LeftButton);tablet(viewport,QEvent::TabletRelease,outside,Qt::LeftButton,Qt::NoButton);
    if(dc->currentToolColorIndex()!=3||UBApplication::undoStack->index()!=undo)return fail("Dragging the stylus off a colour applied it or leaked ink");
    tap(dock->findChild<QToolButton*>("paper-actionMarker"),true);
    if(dc->stylusTool()!=UBStylusTool::Marker)return fail("Stylus cannot select Highlighter from the drawing toolbar");
    tap(dock->findChild<QToolButton*>("paper-actionEraser"),false);
    if(dc->stylusTool()!=UBStylusTool::Eraser)return fail("Stylus cannot select Eraser from the drawing toolbar");
    tap(pen,true);
    if(dc->stylusTool()!=UBStylusTool::Pen||UBApplication::undoStack->index()!=undo||scene->items().size()!=items)return fail("Stylus tool selection created lesson ink");
    auto line=dock->findChild<QToolButton*>("paper-actionLine");const bool dashed=settings->value("Teaching/DashedLines",false).toBool();
    tap(line,true);tap(line,true);
    if(settings->value("Teaching/DashedLines").toBool()==dashed)return fail("Stylus double-tap no longer changes the combined Line style");
    dc->setLineTool(dashed);tap(pen,true);
    if (dc->stylusTool() != UBStylusTool::Pen || !panel->isVisible()
        || UBApplication::undoStack->index() != undo || scene->items().size() != items)
        return fail("Returning from Line to Pen changed the lesson or did not open Pen options");
    auto header = window->findChild<QFrame*>("paperTopBar");
    const QPoint background(2, header->height() / 2);
    if (header->childAt(background))
        return fail("The toolbar background tap would hit a control");
    const QPoint margin = header->mapToGlobal(background);
    tablet(viewport,QEvent::TabletPress,margin,Qt::LeftButton,Qt::LeftButton);
    tablet(viewport,QEvent::TabletRelease,margin,Qt::LeftButton,Qt::NoButton);
    if (UBApplication::undoStack->index() != undo || scene->items().size() != items
        || dc->stylusTool() != UBStylusTool::Pen)
        return fail(QString("Stylus tapping the toolbar background changed the lesson: undo %1/%2, items %3/%4, tool %5")
                    .arg(UBApplication::undoStack->index()).arg(undo)
                    .arg(scene->items().size()).arg(items).arg(dc->stylusTool()));
    const QRect canvasBeforeStroke(viewport->mapToGlobal(QPoint()), viewport->size());
    const QPoint start=viewport->mapToGlobal(QPoint(viewport->width()/2,viewport->height()/3)),end=start+QPoint(90,30);
    tablet(viewport,QEvent::TabletPress,start,Qt::LeftButton,Qt::LeftButton);tablet(viewport,QEvent::TabletMove,end,Qt::NoButton,Qt::LeftButton);tablet(viewport,QEvent::TabletRelease,end,Qt::LeftButton,Qt::NoButton);
    QApplication::processEvents();
    if (canvasBeforeStroke != QRect(viewport->mapToGlobal(QPoint()), viewport->size()))
        return fail("Drawing with pen options open shifted the canvas");
    if(UBApplication::undoStack->index()<=undo)return fail("Routing tablet controls stopped pressure-sensitive canvas drawing");
    UBApplication::undoStack->undo();dc->setColorIndex(0);
    // Propagated tablet packets may have parent-relative local coordinates.
    // Their global position must still land at the same viewport point.
    auto shiftedTablet=[&](QEvent::Type type,const QPoint &global,Qt::MouseButton button,Qt::MouseButtons buttons){
        QTabletEvent event(type,QPointingDevice::primaryPointingDevice(),viewport->mapFromGlobal(global)+QPoint(0,48),global,type==QEvent::TabletRelease?0:.8,0,0,0,0,0,Qt::NoModifier,button,buttons);
        QApplication::sendEvent(viewport,&event);
    };
    shiftedTablet(QEvent::TabletPress,start,Qt::LeftButton,Qt::LeftButton);shiftedTablet(QEvent::TabletMove,end,Qt::NoButton,Qt::LeftButton);shiftedTablet(QEvent::TabletRelease,end,Qt::LeftButton,Qt::NoButton);
    QApplication::processEvents();const auto image=viewport->grab().toImage();const auto expected=viewport->mapFromGlobal((start+end)/2);bool inkAtCursor=false;
    for(int dy=-3;dy<=3;++dy)for(int dx=-3;dx<=3;++dx){const QPoint pixel=(expected+QPoint(dx,dy))*image.devicePixelRatio();if(image.rect().contains(pixel)&&image.pixelColor(pixel).lightness()<180)inkAtCursor=true;}
    if(!inkAtCursor)return fail("Tablet ink is displaced from the global cursor position by parent-relative coordinates");
    restore();window->setProperty("penTrayTabletChecked",true);return true;
}

bool checkShapeThenFunctions(QString *error)
{
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;auto view=board->controlView();auto viewport=view->viewport();
    auto settle=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    class InputProbe : public QObject {
    public:
        int tablets=0,releases=0,mouse=0;
        bool eventFilter(QObject *,QEvent *e) override {if(e->spontaneous()){if(e->type()==QEvent::TabletPress)++tablets;if(e->type()==QEvent::TabletRelease)++releases;if(e->type()==QEvent::MouseButtonPress)++mouse;}return false;}
    } probe;
    qApp->installEventFilter(&probe);
    struct RemoveProbe {QObject *probe;~RemoveProbe(){qApp->removeEventFilter(probe);}} removeProbe{&probe};
#ifdef Q_OS_WIN
    const auto user=GetModuleHandleW(L"user32.dll");
    auto create=reinterpret_cast<HANDLE(WINAPI *)(POINTER_INPUT_TYPE,ULONG,POINTER_FEEDBACK_MODE)>(GetProcAddress(user,"CreateSyntheticPointerDevice"));
    auto inject=reinterpret_cast<BOOL(WINAPI *)(HANDLE,const POINTER_TYPE_INFO*,UINT32)>(GetProcAddress(user,"InjectSyntheticPointerInput"));
    auto destroy=reinterpret_cast<void(WINAPI *)(HANDLE)>(GetProcAddress(user,"DestroySyntheticPointerDevice"));
    HANDLE device=create&&inject&&destroy?create(PT_PEN,1,POINTER_FEEDBACK_NONE):nullptr;
    struct ReleaseDevice {HANDLE device;decltype(destroy) release;~ReleaseDevice(){if(device)release(device);}} releaseDevice{device,destroy};
    if(!device){*error=QString("Windows pen injection unavailable: %1").arg(GetLastError());return false;}
#endif
    for(bool native:{false,true}) {
#ifndef Q_OS_WIN
        if(native)continue;
#endif
        QString injectionError;
        auto packet=[&](QEvent::Type type,const QPoint &global){
#ifdef Q_OS_WIN
            if(native){
                POINTER_TYPE_INFO input={};input.type=PT_PEN;auto &pen=input.penInfo;pen.pointerInfo.pointerType=PT_PEN;pen.pointerInfo.pointerId=1;
                const auto scale=window->devicePixelRatioF();pen.pointerInfo.ptPixelLocation={qRound(global.x()*scale),qRound(global.y()*scale)};
                pen.pointerInfo.pointerFlags=POINTER_FLAG_INRANGE|(type==QEvent::TabletPress?POINTER_FLAG_DOWN|POINTER_FLAG_INCONTACT|POINTER_FLAG_FIRSTBUTTON:type==QEvent::TabletRelease?POINTER_FLAG_UP:POINTER_FLAG_UPDATE|POINTER_FLAG_INCONTACT|POINTER_FLAG_FIRSTBUTTON);
                pen.penMask=PEN_MASK_PRESSURE;pen.pressure=type==QEvent::TabletRelease?0:800;
                if(!inject(device,&input,1))injectionError=QString("InjectSyntheticPointerInput: %1").arg(GetLastError());return;
            }
#endif
            QTabletEvent e(type,QPointingDevice::primaryPointingDevice(),viewport->mapFromGlobal(global),global,type==QEvent::TabletRelease?0:.8,0,0,0,0,0,Qt::NoModifier,type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,type==QEvent::TabletRelease?Qt::NoButton:Qt::LeftButton);QApplication::sendEvent(viewport,&e);
        };
        auto waitForRelease=[&](int before,bool required=true){
            if(!native)return;
            QElapsedTimer deadline;deadline.start();while(probe.releases<=before&&deadline.elapsed()<1500)settle(20);
            if(required&&probe.releases<=before)injectionError="Native pen release was not delivered";
            // Let zero-delay UI actions and toolbar layout finish too.
            settle(30);
        };
        auto tap=[&](QPoint global){
            if(native){const int before=probe.releases;packet(QEvent::TabletPress,global);QTimer::singleShot(35,window,[&,global]{packet(QEvent::TabletRelease,global);});settle(250);waitForRelease(before,false);}
            else {packet(QEvent::TabletPress,global);packet(QEvent::TabletRelease,global);QApplication::processEvents();}
        };
        const auto mode=native?QString("Windows pen"):QString("Qt tablet");
        auto fail=[&](QString message){window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("shape-functions-failure-window.png"));*error=mode+": "+message+QString("; spontaneous tablets=%1 mouse=%2 injection=%3").arg(probe.tablets).arg(probe.mouse).arg(injectionError);return false;};
        window->actionPen->trigger();
        auto doc=UBPersistenceManager::persistenceManager()->createNewDocument(UBPersistenceManager::myDocumentsName,"Triangle then Functions "+mode,true);board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
        window->raise();window->activateWindow();settle(100);
        auto shapes=window->findChild<QToolButton*>("paper-actionTeachingShapes");auto functions=window->findChild<QToolButton*>("paper-actionTeachingFunctions");auto menu=window->findChild<QMenu*>("mathscrapFunctionsMenu");
        if(!shapes||!functions||!menu)return fail("Required buttons missing");
        tap(shapes->mapToGlobal(shapes->rect().center()));
        auto bar=window->findChild<QToolBar*>("lessonShapeToolbar");QToolButton *triangle=nullptr;
        for(auto b:bar->findChildren<QToolButton*>())if(b->defaultAction()&&b->defaultAction()->objectName()=="lessonShape3")triangle=b;
        if(!bar->isVisible()||!triangle)return fail("Shapes tap did not reveal triangle controls");
        tap(triangle->mapToGlobal(triangle->rect().center()));
        const auto a=viewport->mapToGlobal(view->mapFromScene(QPointF(-130,-80))),b=viewport->mapToGlobal(view->mapFromScene(QPointF(130,70)));
        const int firstRelease=probe.releases;packet(QEvent::TabletPress,a);
        if(native){QTimer::singleShot(35,window,[&]{packet(QEvent::TabletMove,(a+b)/2);});QTimer::singleShot(70,window,[&]{packet(QEvent::TabletMove,b);});QTimer::singleShot(105,window,[&]{packet(QEvent::TabletRelease,b);});settle(350);}
        else{packet(QEvent::TabletMove,b);packet(QEvent::TabletRelease,b);QApplication::processEvents();}
        waitForRelease(firstRelease);
        // Synthetic pointer injection is asynchronous. A busy runner may still
        // be dispatching the release after the nominal 350ms interval. Wait
        // for the completed object, not a preview, without relaxing assertions.
        auto shapeCount=[&]{int count=0;for(auto item:scene->items())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->isTeachingShape())++count;return count;};
        if(native){QElapsedTimer deadline;deadline.start();while(shapeCount()==0&&deadline.elapsed()<1500)settle(20);}
        const int triangles=shapeCount();
        if(triangles!=1)return fail(QString("Triangle was not inserted (count %1)").arg(triangles));
        // No intervening tools, colour menus, or programmatic popup reset.
        auto choice=menu->findChild<QAction*>("insertFormula-pythagoras");if(!choice)return fail("Pythagorean action missing");bool selected=false,visible=false;
        auto connection=QObject::connect(choice,&QAction::triggered,window,[&]{selected=true;});
        QTimer guard;guard.setSingleShot(true);QObject::connect(&guard,&QTimer::timeout,window,[]{if(auto p=QApplication::activePopupWidget())p->close();});guard.start(2500);
        // Complete the opener gesture before injecting a second gesture into
        // the popup. Qt can internally forward popup releases, so UI success
        // is asserted by the chosen action and resulting object below.
        tap(functions->mapToGlobal(functions->rect().center()));guard.start(2500);
        QElapsedTimer menuDeadline;menuDeadline.start();while(!menu->isVisible()&&guard.isActive()&&menuDeadline.elapsed()<1500)settle(20);
        visible=menu->isVisible();if(visible)tap(menu->mapToGlobal(menu->actionGeometry(choice).center()));settle(30);
        guard.stop();QObject::disconnect(connection);
        int formulae=0;for(auto item:scene->items())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->fileData().contains("mathscrap-formula"))++formulae;
        if(!selected||formulae!=1||!injectionError.isEmpty())return fail(QString("Functions after triangle: menu=%1 chosen=%2 formulae=%3 Select=%4").arg(visible).arg(selected).arg(formulae).arg(window->actionSelector->isChecked()));
        UBGraphicsSvgItem *formula=nullptr;for(auto item:scene->selectedItems())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->fileData().contains("mathscrap-formula"))formula=svg;
        if(!formula||!formula->Delegate()->frame())return fail("Formula is not genuinely selected after insertion");
        const auto oldPosition=formula->pos();
        const auto from=viewport->mapToGlobal(view->mapFromScene(formula->mapToScene(QPointF(10,formula->boundingRect().height()/2))));
        const auto to=from+QPoint(30,20);
        const int moveRelease=probe.releases;packet(QEvent::TabletPress,from);
        if(native){QTimer::singleShot(35,window,[&]{packet(QEvent::TabletMove,to);});QTimer::singleShot(70,window,[&]{packet(QEvent::TabletRelease,to);});settle(250);}
        else{packet(QEvent::TabletMove,to);packet(QEvent::TabletRelease,to);QApplication::processEvents();}
        waitForRelease(moveRelease);
        if(QLineF(oldPosition,formula->pos()).length()<5)return fail("Formula cannot be dragged immediately after insertion");
        if(native&&probe.tablets==0)return fail("Injected input did not reach Qt as pen events");
        if(native){
            // Check the same native pen popup path on the shape's colour controls.
            if(!bar->isVisible())tap(shapes->mapToGlobal(shapes->rect().center()));
            tap(triangle->mapToGlobal(triangle->rect().center()));
            const auto start=viewport->mapToGlobal(view->mapFromScene(QPointF(-130,-80))),end=viewport->mapToGlobal(view->mapFromScene(QPointF(130,70)));
            const int beforeCount=shapeCount(),secondRelease=probe.releases;
            packet(QEvent::TabletPress,start);QTimer::singleShot(35,window,[&]{packet(QEvent::TabletMove,(start+end)/2);});QTimer::singleShot(70,window,[&]{packet(QEvent::TabletMove,end);});QTimer::singleShot(105,window,[&]{packet(QEvent::TabletRelease,end);});settle(350);
            waitForRelease(secondRelease);
            QElapsedTimer deadline;deadline.start();while(shapeCount()==beforeCount&&deadline.elapsed()<1500)settle(20);
            UBGraphicsSvgItem *target=nullptr;for(auto item:scene->selectedItems())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->isTeachingShape())target=svg;
            if(!target)return fail("Cannot create another triangle after inserting a formula");
            if(!bar->isVisible())tap(shapes->mapToGlobal(shapes->rect().center()));
            for(const auto &name:{QString("lessonShapeBorder"),QString("lessonShapeFill")}){
                auto button=bar->findChild<QToolButton*>(name);auto palette=button->menu();const auto swatches=palette->findChildren<QToolButton*>();if(swatches.size()<3)return fail("Shape colour swatches missing");
                auto swatch=swatches[2];bool clicked=false;auto c=QObject::connect(swatch,&QToolButton::clicked,window,[&]{clicked=true;});
                QTimer guard;guard.setSingleShot(true);QObject::connect(&guard,&QTimer::timeout,window,[&]{palette->close();});guard.start(2500);
                tap(button->mapToGlobal(button->rect().center()));guard.start(2500);QElapsedTimer paletteDeadline;paletteDeadline.start();while(!palette->isVisible()&&guard.isActive()&&paletteDeadline.elapsed()<1500)settle(20);if(palette->isVisible())tap(swatch->mapToGlobal(swatch->rect().center()));settle(30);guard.stop();QObject::disconnect(c);
                QDomDocument styled;styled.setContent(target->fileData());const auto attribute=name.endsWith("Border")?"stroke":"fill";
                const auto expectedColour = UBSettings::settings()->penColors(false).at(2);
                if (!clicked || palette->isVisible()
                    || QColor(styled.elementsByTagName("g").at(0).toElement().attribute(attribute)) != expectedColour)
                    return fail("Native pen cannot apply " + name + " swatch");
            }
            window->setProperty("nativePenInjectionChecked",true);
        }

    }
    window->setProperty("shapeThenFunctionsChecked",true);return true;
}

bool checkTabletMenus(QString *error)
{
    auto window=UBApplication::mainWindow;auto view=UBApplication::boardController->controlView();auto viewport=view->viewport();
    auto packet=[&](QEvent::Type type,const QPoint &global,Qt::MouseButton button,Qt::MouseButtons buttons){QTabletEvent e(type,QPointingDevice::primaryPointingDevice(),viewport->mapFromGlobal(global),global,type==QEvent::TabletRelease?0:(buttons?.8:0),0,0,0,0,0,Qt::NoModifier,button,buttons);QApplication::sendEvent(viewport,&e);};
    auto hover=[&](const QPoint &global){packet(QEvent::TabletMove,global,Qt::NoButton,Qt::NoButton);};
    auto tap=[&](const QPoint &global){hover(global);packet(QEvent::TabletPress,global,Qt::LeftButton,Qt::LeftButton);packet(QEvent::TabletRelease,global,Qt::LeftButton,Qt::NoButton);hover(global);QApplication::processEvents();};
    auto finishPopup=[](){if(QApplication::activePopupWidget()){QEventLoop wait;QTimer::singleShot(500,&wait,&QEventLoop::quit);wait.exec();}};
    auto functions=window->findChild<QToolButton*>("paper-actionTeachingFunctions");auto menu=window->findChild<QMenu*>("mathscrapFunctionsMenu");
    if(!functions||!menu){*error="Functions popup unavailable";return false;}
    bool selected=false,callback=false,menuAtCallback=false;QString popupName;auto choice=menu->actions().first();auto connection=QObject::connect(choice,&QAction::triggered,window,[&]{selected=true;});
    QTimer guard;guard.setSingleShot(true);QObject::connect(&guard,&QTimer::timeout,window,[]{if(auto popup=QApplication::activePopupWidget())popup->close();});guard.start(2000);
    QTimer::singleShot(250,&guard,[&]{callback=true;menuAtCallback=menu->isVisible();if(auto p=QApplication::activePopupWidget())popupName=p->objectName()+p->metaObject()->className();if(menu->isVisible())tap(menu->mapToGlobal(menu->actionGeometry(choice).center()));});
    tap(functions->mapToGlobal(functions->rect().center()));finishPopup();guard.stop();QObject::disconnect(connection);
    if(!selected||menu->isVisible()){window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("popup-failure-window.png"));*error=QString("Functions menu: selected=%1 visible=%2 buttonVisible=%3 timer=%4 menuAtTimer=%5 popup=%6 button=%7,%8").arg(selected).arg(menu->isVisible()).arg(functions->isVisible()).arg(callback).arg(menuAtCallback).arg(popupName).arg(functions->mapToGlobal(QPoint()).x()).arg(functions->mapToGlobal(QPoint()).y());return false;}
    menu->popup(functions->mapToGlobal(QPoint(0,-menu->sizeHint().height())));QApplication::processEvents();
    // The menu follows the toolbar. Pick a point on the canvas outside its actual bounds.
    const QRect canvasBounds(viewport->mapToGlobal(QPoint()), viewport->size());
    const auto freeArea = QRegion(canvasBounds.adjusted(24,24,-24,-24))
        .subtracted(QRegion(menu->frameGeometry().adjusted(-12,-12,12,12)));
    QRect outside;
    for (const auto &part : freeArea)
        if (part.width()*part.height() > outside.width()*outside.height()) outside = part;
    if (!menu->isVisible() || outside.isEmpty()) { *error="Cannot locate canvas outside Functions menu"; return false; }
    const int before=UBApplication::undoStack->index();
    tap(outside.center());
    if(menu->isVisible()||UBApplication::undoStack->index()!=before){*error="Stylus outside tap did not dismiss Functions safely";return false;}
    auto board=UBApplication::boardController;
    auto doc=UBPersistenceManager::persistenceManager()->createNewDocument(UBPersistenceManager::myDocumentsName,"Stylus shape menus",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
    auto shapes=window->findChild<QAction*>("actionTeachingShapes");shapes->trigger();QApplication::processEvents();
    auto bar=window->findChild<QToolBar*>("lessonShapeToolbar");auto panel=bar->findChild<QWidget*>("compactShapePanel");
    QToolButton *triangle=nullptr;for(auto b:panel->findChildren<QToolButton*>())if(b->defaultAction()&&b->defaultAction()->objectName()=="lessonShape3")triangle=b;
    if(!triangle||bar->height()>115||bar->width()>window->width()){*error="Grouped shape controls are missing or oversized";return false;}
    tap(triangle->mapToGlobal(triangle->rect().center()));if(!triangle->isChecked()){*error="Stylus cannot select a shape directly";return false;}
    auto drawShape=[&]() -> UBGraphicsSvgItem* {
        if(!bar->isVisible())shapes->trigger();
        tap(triangle->mapToGlobal(triangle->rect().center()));
        const auto a=viewport->mapToGlobal(view->mapFromScene(QPointF(-130,-80))),b=viewport->mapToGlobal(view->mapFromScene(QPointF(130,70)));
        packet(QEvent::TabletPress,a,Qt::LeftButton,Qt::LeftButton);packet(QEvent::TabletMove,b,Qt::NoButton,Qt::LeftButton);packet(QEvent::TabletRelease,b,Qt::LeftButton,Qt::NoButton);hover(b);QApplication::processEvents();
        for(auto item:scene->selectedItems())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->isTeachingShape()){if(!bar->isVisible())shapes->trigger();return svg;}
        return nullptr;
    };
    auto drawn=drawShape();if(!drawn){*error="Stylus cannot draw the first shape before changing its appearance";return false;}
    auto width=bar->findChild<QToolButton*>("compactShapeWidth1");
    tap(width->mapToGlobal(width->rect().center()));tap(width->mapToGlobal(width->rect().center()));
    if(!width->isChecked()){*error="Compact shape preset selection toggled off";return false;}
    // Exercise actual QWidgetAction colour swatches with the stylus.
    for(const auto &name:{QString("lessonShapeBorder"),QString("lessonShapeFill")})for(int index:{2,5}){
        auto button=bar->findChild<QToolButton*>(name);auto palette=button->menu();
        auto swatches=palette->findChildren<QToolButton*>();if(swatches.size()<=index){*error="Shape swatches missing";return false;}
        auto swatch=swatches[index];bool clicked=false;auto c=QObject::connect(swatch,&QToolButton::clicked,window,[&]{clicked=true;});
        const int undo=UBApplication::undoStack->index();
        guard.start(2000);QTimer::singleShot(250,&guard,[&]{if(palette->isVisible())tap(swatch->mapToGlobal(swatch->rect().center()));});
        tap(button->mapToGlobal(button->rect().center()));finishPopup();guard.stop();QObject::disconnect(c);
        if(!clicked||palette->isVisible()){*error="Stylus cannot choose an actual swatch: "+name;return false;}
        if(UBApplication::undoStack->index()>undo+1){*error="Shape swatch tap created extra lesson ink";return false;}
        QDomDocument styled;styled.setContent(drawn->fileData());const auto g=styled.elementsByTagName("g").at(0).toElement();
        const QString attribute=name.endsWith("Border")?"stroke":"fill";
        const auto expectedColour = UBSettings::settings()->penColors(false).at(index);
        if (QColor(g.attribute(attribute)) != expectedColour) {
            *error = "Stylus colour did not apply to the selected shape: " + name;
            return false;
        }
        drawn=drawShape();if(!drawn){*error="Cannot draw another shape after changing its appearance";return false;}
        QDomDocument next;
        next.setContent(drawn->fileData());
        if (QColor(next.elementsByTagName("g").at(0).toElement().attribute(attribute)) != expectedColour) {
            *error = "Next shape lost the colour selected by stylus";
            return false;
        }

    }
    // Hover over a popup and dismiss it with the mouse: the next stylus press must
    // still start a new gesture (hover is never tip contact).
    menu->popup(functions->mapToGlobal(QPoint(0,-menu->sizeHint().height())));QApplication::processEvents();
    hover(menu->mapToGlobal(menu->rect().center()));menu->close();QApplication::processEvents();
    selected=false;connection=QObject::connect(choice,&QAction::triggered,window,[&]{selected=true;});
    guard.start(2000);QTimer::singleShot(250,&guard,[&]{if(menu->isVisible())tap(menu->mapToGlobal(menu->actionGeometry(choice).center()));});
    tap(functions->mapToGlobal(functions->rect().center()));finishPopup();guard.stop();QObject::disconnect(connection);
    if(!selected||menu->isVisible()){*error="Functions stylus tap stopped working after popup hover and dismissal";return false;}
    // A menu action may enter a modal loop before trigger() returns. Its
    // dialog must receive tablet packets rather than the old toolbar gesture.
    class TabletProbeDialog : public QDialog {
    public:
        using QDialog::QDialog;
        int packets=0;
        bool event(QEvent *e) override {
            if(e->type()==QEvent::TabletMove||e->type()==QEvent::TabletPress||e->type()==QEvent::TabletRelease){++packets;e->ignore();return true;}
            return QDialog::event(e);
        }
    };
    auto modalAction=menu->addAction("Tablet modal regression");bool modalReached=false,modalBlocked=false;
    auto modalConnection=QObject::connect(modalAction,&QAction::triggered,window,[&]{
        TabletProbeDialog dialog(window);dialog.setTabletTracking(true);dialog.resize(180,80);dialog.move(viewport->mapToGlobal(QPoint(viewport->width()/2,viewport->height()/4)));
        QTimer::singleShot(0,&dialog,[&]{
            const auto local=dialog.rect().center(),global=dialog.mapToGlobal(local);
            for(auto type:{QEvent::TabletMove,QEvent::TabletPress,QEvent::TabletRelease}){
                QTabletEvent e(type,QPointingDevice::primaryPointingDevice(),local,global,type==QEvent::TabletPress?.8:0,0,0,0,0,0,Qt::NoModifier,type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,type==QEvent::TabletPress?Qt::LeftButton:Qt::NoButton);
                QApplication::sendEvent(&dialog,&e);
            }
            modalBlocked=dialog.packets!=3;modalReached=true;dialog.accept();
        });dialog.exec();
    });
    guard.start(2000);QTimer::singleShot(250,&guard,[&]{if(menu->isVisible())tap(menu->mapToGlobal(menu->actionGeometry(modalAction).center()));});
    tap(functions->mapToGlobal(functions->rect().center()));finishPopup();guard.stop();QObject::disconnect(modalConnection);delete modalAction;
    if(!modalReached||modalBlocked){*error="A menu action's modal dialog inherited the old stylus gesture";return false;}
    window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("compact-shapes-window.png"));
    window->actionPen->trigger();window->setProperty("tabletMenusChecked",true);return true;
}

bool checkEraseAll(QString *error)
{
    auto fail=[error](const QString &message){*error=message;return false;};
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;auto dc=UBDrawingController::drawingController();
    auto manager=UBPersistenceManager::persistenceManager();
    auto doc=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Erase All regression",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
    auto paper=window->findChild<UBPaperInk*>();paper->sync();QApplication::processEvents();
    auto eraser=window->findChild<QToolButton*>("paper-actionEraser");auto viewport=board->controlView()->viewport();
    if(!eraser||!eraser->isVisible())return fail("Erase All regression cannot reach Eraser");
    auto settle=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
    auto tap=[&](QToolButton *target){const QPoint global=target->mapToGlobal(target->rect().center());
        for(auto type:{QEvent::TabletPress,QEvent::TabletRelease}){
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
            QTabletEvent event(type,QPointingDevice::primaryPointingDevice(),viewport->mapFromGlobal(global),global,type==QEvent::TabletRelease?0:.8,0,0,0,0,0,Qt::NoModifier,Qt::LeftButton,type==QEvent::TabletRelease?Qt::NoButton:Qt::LeftButton);
#else
            QTabletEvent event(type,viewport->mapFromGlobal(global),global,QTabletEvent::Stylus,QTabletEvent::Pen,type==QEvent::TabletRelease?0:.8,0,0,0,0,0,Qt::NoModifier,1,Qt::LeftButton,type==QEvent::TabletRelease?Qt::NoButton:Qt::LeftButton);
#endif
            QApplication::sendEvent(viewport,&event);
        }QApplication::processEvents();
    };
    window->actionLine->trigger();dc->setPenColor(false,Qt::black,0);dc->setColorIndex(0);dc->setLineWidthIndex(2);
    scene->inputDevicePress(QPointF(-170,0));scene->inputDeviceMove(QPointF(170,0));scene->inputDeviceRelease();
    window->actionMarker->trigger();scene->inputDevicePress(QPointF(-150,50));scene->inputDeviceMove(QPointF(150,50));scene->inputDeviceRelease();
    const QByteArray svg="<svg xmlns='http://www.w3.org/2000/svg' width='20' height='20'><rect width='20' height='20' fill='#ffdd00'/></svg>";
    auto shape=scene->addSvg(QUrl(),QPointF(0,100),svg);scene->clearSelection();
    auto render=[scene]{QImage image(800,600,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter p(&image);const auto context=scene->renderingContext();scene->setRenderingContext(UBGraphicsScene::NonScreen);scene->render(&p,QRectF(0,0,800,600),QRectF(-400,-300,800,600));scene->setRenderingContext(context);return image;};
    auto strokes=[scene]{int count=0;for(auto item:scene->items())if(item->type()==UBGraphicsStrokesGroup::Type)++count;return count;};
    auto covers=window->findChild<UBLessonTools*>();if(!covers)return fail("Cover tools missing from Erase All check");
    auto protectedCover=covers->addCover();protectedCover->setCoverLocked(false);protectedCover->setPos(220,130);protectedCover->setScale(.35);protectedCover->setCoverLocked(true);
    const QByteArray shadeSvg="<svg xmlns='http://www.w3.org/2000/svg' width='60' height='50' data-screen-shade='true'><metadata id='lessonboard-cover'>covered</metadata><rect x='0' y='20' width='60' height='30' fill='#334155'/></svg>";
    auto protectedShade=scene->addSvg(QUrl(),QPointF(250,-180),shadeSvg);protectedShade->setCoverLocked(true);scene->clearSelection();
    const auto coverData=protectedCover->fileData(),shadeData=protectedShade->fileData();const auto coverPos=protectedCover->pos(),shadePos=protectedShade->pos();
    auto overlaysPreserved=[&]{return protectedCover->scene()==scene&&protectedShade->scene()==scene&&protectedCover->fileData()==coverData&&protectedShade->fileData()==shadeData&&protectedCover->pos()==coverPos&&protectedShade->pos()==shadePos&&protectedCover->Delegate()->isLocked()&&protectedShade->Delegate()->isLocked();};
    const auto before=render();const int strokeCount=strokes(),undo=UBApplication::undoStack->index();
    if(strokeCount<2)return fail("Erase All fixture did not create ink and highlighting");
    tap(eraser);tap(eraser);settle(QApplication::doubleClickInterval()+80);
    if(eraser->text()!=QObject::tr("Eraser")||render()!=before||UBApplication::undoStack->index()!=undo)return fail("Double-tapping Eraser changed its mode or modified the page");
    auto eraseAll=window->findChild<QToolButton*>("paper-actionPaperEraseAll");
    if(!eraseAll||!eraseAll->isVisible())return fail("Separate Erase All button is missing");
    tap(eraseAll);settle(80);const auto after=render();
    if(!overlaysPreserved()||strokes()!=0||shape->scene()!=scene||after==before||UBApplication::undoStack->index()!=undo+1)return fail("Stylus Erase All did not remove only annotations in one undo step");
    UBApplication::undoStack->undo();if(render()!=before||strokes()!=strokeCount)return fail("Erase All Undo did not restore handwriting and highlighting");
    UBApplication::undoStack->redo();if(render()!=after||strokes()!=0)return fail("Erase All Redo did not restore cleared result");
    UBApplication::undoStack->undo();const int restoredUndo=UBApplication::undoStack->index();
    tap(eraser);tap(eraser);settle(QApplication::doubleClickInterval()+80);
    if(eraser->text()!=QObject::tr("Eraser")||render()!=before||UBApplication::undoStack->index()!=restoredUndo||dc->stylusTool()!=UBStylusTool::Eraser)return fail("Stylus double-tap back to Eraser cleared ink or failed to select Eraser");
    board->clearScene();if(!overlaysPreserved())return fail("Clear Page removed or changed a cover or screen shade");
    window->actionPen->trigger();window->setProperty("eraseAllChecked",true);return true;
}

bool checkCircleErase(QString *error)
{
    auto fail=[error](const QString &message){*error=message;return false;};
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;auto dc=UBDrawingController::drawingController();
    auto manager=UBPersistenceManager::persistenceManager();
    auto doc=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Circle and Tap regression",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
    window->actionLine->trigger();dc->setPenColor(false,Qt::black,0);dc->setColorIndex(0);dc->setLineWidthIndex(2);
    scene->inputDevicePress(QPointF(-170,0));scene->inputDeviceMove(QPointF(170,0));scene->inputDeviceRelease();
    const QByteArray svg="<svg xmlns='http://www.w3.org/2000/svg' width='20' height='20'><rect width='20' height='20' fill='#ffdd00'/></svg>";
    auto shape=scene->addSvg(QUrl(),QPointF(0,20),svg);scene->clearSelection();
    auto render=[scene]{QImage image(800,600,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter p(&image);const auto context=scene->renderingContext();scene->setRenderingContext(UBGraphicsScene::NonScreen);scene->render(&p,QRectF(0,0,800,600),QRectF(-400,-300,800,600));scene->setRenderingContext(context);return image;};
    const QImage before=render();const auto shapeData=shape->fileData();
    window->actionEraser->trigger();
    auto loop=[&]{
        for(int i=0;i<=36;++i){const qreal angle=i*6.283185307179586/36;const QPointF pt(70*qCos(angle),70*qSin(angle));if(i==0)scene->inputDevicePress(pt);else scene->inputDeviceMove(pt);}
        scene->inputDeviceRelease();
    };
    const int undoBefore=UBApplication::undoStack->index();loop();
    if(!scene->circleEraseReady()||render()!=before||UBApplication::undoStack->index()!=undoBefore)return fail("Drawing an erase loop changed lesson ink before confirmation");
    scene->inputDevicePress(QPointF(0,0));scene->inputDeviceRelease();const auto after=render();
    if(scene->circleEraseReady()||after.pixelColor(400,300).lightness()<230||after.pixelColor(260,300).lightness()>80||after.pixelColor(540,300).lightness()>80)return fail("Circle erase did not clip only the inside of crossing ink");
    if(shape->scene()!=scene||shape->fileData()!=shapeData||UBApplication::undoStack->index()!=undoBefore+1)return fail("Circle erase changed a shape or created multiple undo steps");
    UBApplication::undoStack->undo();if(render()!=before)return fail("Circle erase Undo did not restore all ink");
    UBApplication::undoStack->redo();if(render()!=after)return fail("Circle erase Redo did not restore the clipped result");
    loop();scene->inputDevicePress(QPointF(160,160));scene->inputDeviceRelease();
    if(scene->circleEraseReady()||render()!=after)return fail("Outside tap did not cancel circle erasing");
    loop();window->actionPen->trigger();if(scene->circleEraseReady())return fail("Switching tools did not cancel circle erase");
    window->actionEraser->trigger();scene->inputDevicePress(QPointF(140,-20));scene->inputDeviceMove(QPointF(140,20));scene->inputDeviceRelease();
    if(render().pixelColor(540,300).lightness()<230)return fail("Ordinary open-stroke erasing stopped working");
    window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("circle-erase-window.png"));
    auto next=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Native drawing checks",true);board->setActiveDocumentScene(next,0);
    window->setProperty("circleEraseChecked",true);return true;
}

bool checkShapeToolbar(QString *error)
{
    auto fail=[error](const QString &s){*error=s;return false;};
    auto window=UBApplication::mainWindow;auto board=UBApplication::boardController;
    auto manager=UBPersistenceManager::persistenceManager();
    auto palette=window->findChild<UBToolbarButtonGroup*>("lessonColourPalette");
    // Compare actual painted colour areas, including selected versus unselected.
    for(int i=0;i<10;++i) {
        auto b=palette->findChild<QToolButton*>(QString("lessonColour%1").arg(i+1));
        b->click(); b->clearFocus();
        const auto colour=b->property("swatchColour").value<QColor>();
        auto image=b->grab().toImage();int count=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)if(image.pixelColor(x,y)==colour)++count;
        const int expected=qRound(18*image.devicePixelRatio())*qRound(18*image.devicePixelRatio());
        if(count!=expected)return fail(QString("Colour %1 painted %2 pixels, expected %3").arg(i).arg(count).arg(expected));
    }
    auto customize=window->findChild<QAction*>("actionTeachingCustomize");bool clean=true;
    QTimer::singleShot(0,window,[&]{auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d){clean=false;return;}for(auto list:d->findChildren<QListWidget*>())for(int i=0;i<list->count();++i)if(list->item(i)->text().startsWith("teachingGroup")||list->item(i)->data(Qt::UserRole).toString()=="teachingGroup3"||list->item(i)->data(Qt::UserRole).toString()=="actionPointer")clean=false;d->reject();});
    customize->trigger();if(!clean)return fail("Unnamed spacer remains in toolbar customization");
    auto doc=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Shape toolbar regression",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
    auto action=window->findChild<QAction*>("actionTeachingShapes");if(!action)return fail("Shapes action unavailable");action->trigger();QApplication::processEvents();
    auto bar=window->findChild<QToolBar*>("lessonShapeToolbar");if(!bar||!bar->isVisible())return fail("Shapes did not reveal its toolbar");
    auto width=bar->findChild<QComboBox*>("lessonShapeWidth");auto sides=bar->findChild<QSpinBox*>("lessonPolygonSides");
    if(!width||!sides||bar->findChild<QSlider*>("lessonShapeOpacity")||bar->findChild<QComboBox*>("lessonShapeBorderStyle")||window->findChild<QAction*>("lessonShapeNoBorder"))return fail("Shape controls are missing or retired controls remain");
    auto selectButton=window->findChild<QToolButton*>("paper-actionSelector");
    if(selectButton&&selectButton->isChecked())return fail("Shapes and Select are simultaneously highlighted");
    auto view=board->controlView();auto viewport=view->viewport();
    auto draw=[&](int type,bool tablet=false,Qt::KeyboardModifiers modifiers=Qt::NoModifier) -> UBGraphicsSvgItem* {
        auto choice=bar->findChild<QAction*>(QString("lessonShape%1").arg(type));if(!choice)return nullptr;choice->trigger();
        const QPointF start=view->mapFromScene(QPointF(-150,-100)),end=view->mapFromScene(QPointF(150,60));
        auto send=[&](QEvent::Type t,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
            if(tablet){QTabletEvent e(t,QPointingDevice::primaryPointingDevice(),p,viewport->mapToGlobal(p.toPoint()),.8,0,0,0,0,0,modifiers,button,buttons);QApplication::sendEvent(viewport,&e);}
            else{QMouseEvent e(t,p,viewport->mapToGlobal(p.toPoint()),button,buttons,modifiers);QApplication::sendEvent(viewport,&e);}
        };
        send(tablet?QEvent::TabletPress:QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        send(tablet?QEvent::TabletMove:QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton);
        send(tablet?QEvent::TabletRelease:QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton);
        for(auto item:scene->selectedItems())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->isTeachingShape())return svg;
        return nullptr;
    };
    const QList<int> types={0,4,3,5,8,9,10,11,12,13,14,15};
    for(bool tablet:{false,true})for(int type:types){
        auto shape=draw(type,tablet);if(!shape)return fail(QString("Drawing failed for shape %1, tablet %2").arg(type).arg(tablet));
        QDomDocument d;d.setContent(shape->fileData());if(d.elementsByTagName("metadata").at(0).toElement().text().toInt()!=type)return fail("Wrong shape geometry inserted");
        if(type==5&&!shape->fileData().contains("lessonboard-shape-outline-marker"))return fail("Right-angle marker missing");
        if(type>=10&&!shape->fileData().contains("lessonboard-shape-outline-hidden"))return fail("Hidden edges missing");
        if(!shape->Delegate()->frame()||!shape->Delegate()->frame()->isVisible())return fail("Inserted shape selection controls are not ready");
        if(action->isChecked()||(selectButton&&!selectButton->isChecked()))return fail("Insertion did not switch visibly to Select");
        const auto before=shape->pos();const auto a=view->mapFromScene(shape->mapToScene(shape->boundingRect().center()));const auto b=a+QPoint(30,20);
        auto send=[&](QEvent::Type t,QPoint point,Qt::MouseButton button,Qt::MouseButtons buttons){
            if(tablet){QTabletEvent e(t,QPointingDevice::primaryPointingDevice(),point,viewport->mapToGlobal(point),.8,0,0,0,0,0,Qt::NoModifier,button,buttons);QApplication::sendEvent(viewport,&e);}
            else{QMouseEvent e(t,point,viewport->mapToGlobal(point),button,buttons,Qt::NoModifier);QApplication::sendEvent(viewport,&e);}
        };
        send(tablet?QEvent::TabletPress:QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
        send(tablet?QEvent::TabletMove:QEvent::MouseMove,b,Qt::NoButton,Qt::LeftButton);
        send(tablet?QEvent::TabletRelease:QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
        if(QLineF(before,shape->pos()).length()<5)return fail(QString("Inserted shape %1 cannot be dragged immediately by its body; tablet=%2 selected=%3 tool=%4 start=%5,%6 end=%7,%8").arg(type).arg(tablet).arg(shape->isSelected()).arg(UBDrawingController::drawingController()->stylusTool()).arg(a.x()).arg(a.y()).arg(b.x()).arg(b.y()));
        UBApplication::undoStack->undo();if(QLineF(before,shape->pos()).length()>.1)return fail("Shape movement undo failed");UBApplication::undoStack->redo();
    }
    for(int type:{0,4,3,8}){
        auto shape=draw(type,false,Qt::ControlModifier|Qt::ShiftModifier);if(!shape)return fail("Constrained shape drawing failed");
        auto r=shape->boundingRect().adjusted(12,12,-12,-12);
        if(qAbs(r.height()/r.width()-UBShapeGeometry::ratio(type))>.01)return fail("Ctrl + Shift shape geometry is wrong");
    }
    // Exercise the actual resize handler, including edge grips, after free drawing.
    for(int type:{0,4,3,8,9})for(bool edge:{false,true}){
        auto shape=draw(type);auto frame=shape->Delegate()->frame();if(!frame)return fail("Resize frame missing");
        auto local=edge?QPointF(frame->rect().right()-2,frame->rect().center().y()):frame->rect().bottomRight()-QPointF(2,2);
        auto start=frame->mapToScene(local),end=start+QPointF(45,25);
        auto keys=type==9?Qt::NoModifier:Qt::ControlModifier|Qt::ShiftModifier;
        const auto originalTransform=shape->transform();
        auto send=[&](QEvent::Type t,QPointF at){auto point=view->mapFromScene(at);QMouseEvent e(t,point,viewport->mapToGlobal(point),t==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,t==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,keys);QApplication::sendEvent(viewport,&e);};
        send(QEvent::MouseButtonPress,start);send(QEvent::MouseMove,end);send(QEvent::MouseButtonRelease,end);
        if(shape->transform()==originalTransform)return fail("Resize gesture was not delivered to the shape frame");
        const auto r=shape->boundingRect().adjusted(12,12,-12,-12);
        double w=QLineF(shape->mapToScene(r.topLeft()),shape->mapToScene(r.topRight())).length();
        double h=QLineF(shape->mapToScene(r.topLeft()),shape->mapToScene(r.bottomLeft())).length();
        if(qAbs(h/w-UBShapeGeometry::ratio(type))>.01)return fail("Shape resize constraint failed");
    }
    sides->setValue(3);auto regularTriangle=draw(9);
    if(!regularTriangle||!regularTriangle->Delegate()->testUBFlags(GF_RESPECT_RATIO))return fail("Three-sided regular polygon lost proportional resizing");
    for(auto child:regularTriangle->childItems())if(dynamic_cast<QGraphicsEllipseItem*>(child))return fail("Regular polygon must not expose editable triangle vertices");
    sides->setValue(5);
    int visibleShapes=0;
    for(auto b:bar->findChild<QWidget*>("compactShapePanel")->findChildren<QToolButton*>())if(b->defaultAction()){
        ++visibleShapes;auto id=b->defaultAction()->objectName();if(id=="lessonShape1"||id=="lessonShape2"||id=="lessonShape6"||id=="lessonShape7")return fail("Retired shape remains in tray");
    }
    if(visibleShapes!=12)return fail("Expected twelve shape tools");
    auto stylePage=manager->createDocumentSceneAt(doc,1,false);board->setActiveDocumentScene(doc,1);scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
    auto target=draw(0);if(!target)return fail("Cannot draw styled rectangle");
    width->setCurrentIndex(width->findData(8.));
    auto border=bar->findChild<QToolButton*>("lessonShapeBorder");auto fill=bar->findChild<QToolButton*>("lessonShapeFill");
    auto borderSwatches=border->menu()->findChildren<QToolButton*>();auto fillSwatches=fill->menu()->findChildren<QToolButton*>();
    if(borderSwatches.size()!=10||fillSwatches.size()!=10)return fail("Border/fill colour palettes unavailable");
    borderSwatches[0]->click();fillSwatches[4]->click();
    QDomDocument edited;edited.setContent(target->fileData());auto g=edited.elementsByTagName("g").at(0).toElement();
    if(g.attribute("stroke")=="none"||g.attribute("fill")=="none"||g.attribute("fill-opacity").toDouble()!=1||g.attribute("stroke-dasharray")!="none"||g.attribute("stroke-width").toDouble()!=8)return fail("Shape styling is not solid and fully opaque");
    const auto after=target->fileData();UBApplication::undoStack->undo();UBApplication::undoStack->redo();if(target->fileData()!=after)return fail("Shape styling redo failed");
    manager->persistDocumentScene(doc,scene,1,true,true);
    auto loaded=UBSvgSubsetAdaptor::loadScene(doc,1);bool found=false;
    for(auto item:loaded->items())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item))if(svg->isTeachingShape()&&svg->fileData()==target->fileData())found=true;
    if(!found)return fail("Styled shape did not survive fresh reload");
    if(!bar->isVisible())action->trigger();
    QApplication::processEvents();
    if(auto paper=window->findChild<UBPaperInk*>()){paper->sync();QEventLoop settle;QTimer::singleShot(60,&settle,&QEventLoop::quit);settle.exec();}
    window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("shape-toolbar-window.png"));
    if (window->width() >= 1000 && !UBSettings::settings()->value("Teaching/TouchFriendly", false).toBool()) {
        auto widthButton = bar->findChild<QToolButton*>("compactShapeWidth0");
        if (!widthButton || qAbs(widthButton->mapToGlobal(widthButton->rect().center()).y()
                                 - border->mapToGlobal(border->rect().center()).y()) > 2
            || bar->height() > 60)
            return fail(QString("Shape controls did not fit in one row: toolbar %1, controls %2, window %3")
                        .arg(bar->height()).arg(bar->findChild<QWidget*>("compactShapePanel")->height())
                        .arg(window->width()));
    }
    const int shapeBottom = bar->mapToGlobal(bar->rect().bottomLeft()).y();
    const int canvasTop = viewport->mapToGlobal(QPoint()).y();
    if (!window->menuWidget()->isAncestorOf(bar) || bar->height() > 300 || shapeBottom >= canvasTop)
        return fail(QString("Shape panel bounds: height %1, bottom %2, canvas top %3")
                    .arg(bar->height()).arg(shapeBottom).arg(canvasTop));
    window->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("shape-toolbar-window.png"));
    window->actionPen->trigger();if(bar->isVisible())return fail("Pen did not dismiss shape controls");
    action->trigger();if(UBDrawingController::drawingController()->stylusTool()!=UBStylusTool::Selector)return fail("Shapes did not activate selection for an existing shape");auto shapeChoice=bar->findChild<QAction*>("lessonShape0");shapeChoice->trigger();
    // Escape cancels a preview without inserting a shape or an undo command.
    const int count=scene->items().size(),undo=UBApplication::undoStack->index();
    const QPointF pos=view->mapFromScene(QPointF(20,20));QMouseEvent press(QEvent::MouseButtonPress,pos,viewport->mapToGlobal(pos.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(viewport,&press);
    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(viewport,&escape);
    if(scene->items().size()!=count||UBApplication::undoStack->index()!=undo)return fail("Cancelled shape left content or undo state");
    window->actionPen->trigger();
    auto next=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Native drawing checks",true);board->setActiveDocumentScene(next,0);
    window->setProperty("shapeToolbarChecked",true);return true;
}

bool checkLessonControlsAndShapes(QString *error)
{
    auto window = UBApplication::mainWindow;
    auto board = UBApplication::boardController;
    auto dc = UBDrawingController::drawingController();
    auto manager = UBPersistenceManager::persistenceManager();
    auto fail = [error](const QString &message) { *error = message; return false; };
    const QDir output = QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir();
    auto palette = window->findChild<UBToolbarButtonGroup*>("lessonColourPalette");
    if (!palette || !palette->property("colourGrid").toBool()) return fail("Two-row colour palette unavailable");
    palette->displayText(true); palette->layout()->activate();
    for (int i = 0; i < 10; ++i) {
        auto button = palette->findChild<QToolButton*>(QString("lessonColour%1").arg(i+1));
        auto first = palette->findChild<QToolButton*>(i<5 ? "lessonColour1" : "lessonColour6");
        if (!button || !first || button->height()>32 || button->y()!=first->y()) return fail("Colour row has incorrect geometry");
        button->click();
        if (dc->currentToolColorIndex()!=i) return fail("Colour swatch selected the wrong palette index");
    }
    if (palette->width()>220 || palette->height()>75 || window->boardToolBar->height()>85 || palette->findChild<QToolButton*>("lessonColour6")->y()<=palette->findChild<QToolButton*>("lessonColour1")->y()) return fail("Colours must occupy two rows of five");
    auto dash = window->findChild<QAction*>("actionTeachingDash");
    auto customize = window->findChild<QAction*>("actionTeachingCustomize");
    auto penPalettes = window->findChildren<UBStylusPalette*>();
    if (!dash || !customize || penPalettes.isEmpty()) return fail("Line tool controls unavailable");
    for (auto pen : penPalettes) if (!pen->actions().contains(dash)) return fail("Dashed Line is absent from a pen palette");
    dc->setStylusTool(UBStylusTool::Pen);dash->trigger();
    if(dc->stylusTool()!=UBStylusTool::Line||!UBSettings::settings()->value("Teaching/DashedLines").toBool()||!dash->isChecked()||window->actionLine->isChecked())return fail("Dashed Line did not immediately select the dashed drawing tool");
    dash->trigger();if(!dash->isChecked())return fail("Clicking active Dashed Line switched it off");
    auto doc=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Toolbar and uniform outline regression",true);
    board->setActiveDocumentScene(doc,0);auto scene=board->activeScene();scene->setNominalSize(800,600);scene->setBackground(false,plain);
    dc->setPenColor(false,Qt::black,0);dc->setColorIndex(0);dc->setLineWidthIndex(1);
    auto line=[&](double y){scene->inputDevicePress(QPointF(-150,y));scene->inputDeviceMove(QPointF(150,y));scene->inputDeviceRelease();};
    line(100);window->actionLine->trigger();
    if(UBSettings::settings()->value("Teaching/DashedLines").toBool()||dash->isChecked()||!window->actionLine->isChecked())return fail("Solid Line did not select a solid drawing tool");
    dc->setLineWidthIndex(1);line(120);dc->setStylusTool(UBStylusTool::Selector);scene->clearSelection();
    auto render=[](std::shared_ptr<UBGraphicsScene> page){QImage image(800,600,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter p(&image);page->render(&p,QRectF(0,0,800,600),QRectF(-400,-300,800,600));return image;};
    auto lines=render(scene);int ink=0,gaps=0,solid=0;
    for(int x=260;x<540;++x){if(lines.pixelColor(x,400).lightness()<80)++ink;else ++gaps;if(lines.pixelColor(x,420).lightness()<80)++solid;}
    if(ink<20||gaps<20||solid<275)return fail("Dashed/solid line rendering does not match the selected tool");
    const QByteArray data="<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"120\" height=\"100\" viewBox=\"0 0 120 100\"><metadata id=\"teaching-shape\">0</metadata><g stroke=\"black\" fill=\"#ffdd00\" stroke-width=\"3\"><rect x=\"10\" y=\"10\" width=\"100\" height=\"80\"/></g></svg>";
    auto shape=scene->addSvg(QUrl(),QPointF(),data);shape->setPos(-180,-50);shape->setScale(1);shape->setTransform(QTransform());scene->clearSelection();
    auto uniform=[&](const QImage &image,UBGraphicsSvgItem *item){
        auto widthAt=[&](QPointF a,QPointF b){auto direction=b-a;QPointF n(-direction.y(),direction.x());n/=qSqrt(n.x()*n.x()+n.y()*n.y());const auto mid=(a+b)/2+QPointF(400,300);int count=0;for(int i=-8;i<=8;++i){auto p=mid+n*i;if(image.pixelColor(qRound(p.x()),qRound(p.y())).lightness()<80)++count;}return count;};
        int a=widthAt(item->mapToScene(QPointF(10,10)),item->mapToScene(QPointF(110,10)));
        int b=widthAt(item->mapToScene(QPointF(10,10)),item->mapToScene(QPointF(10,90)));
        qWarning()<<"Uniform outline measured"<<a<<b;
        return a>=2&&a<=5&&b>=2&&b<=5&&qAbs(a-b)<=1;
    };
    manager->persistDocumentScene(doc,scene,0,true,true);
    const auto sharedId=shape->uuid();const QString oldPath=doc->persistencePath()+"/images/"+sharedId.toString()+".svg";QFile old(oldPath);old.open(QIODevice::ReadOnly);const auto originalBytes=old.readAll();old.close();
    auto second=manager->createDocumentSceneAt(doc,1,false);auto twin=second->addSvg(QUrl(),QPointF(),shape->fileData());twin->setUuid(sharedId);twin->setPos(-180,-50);twin->setScale(1);twin->setTransform(QTransform());manager->persistDocumentScene(doc,second,1,true,true);
    for(const auto &matrix:{QTransform().scale(3,1),QTransform().scale(.5,2),QTransform().rotate(90).scale(2,.7)}){
        shape->setTransform(matrix);scene->clearSelection();auto image=render(scene);
        if(!uniform(image,shape))return fail("Shape outline stretched unevenly");
        QImage svgImage(800,600,QImage::Format_ARGB32_Premultiplied);svgImage.fill(Qt::white);QPainter p(&svgImage);p.translate(400,300);p.setTransform(shape->sceneTransform(),true);QSvgRenderer svg(shape->fileData());svg.render(&p,QRectF(0,0,120,100));p.end();
        if(!uniform(svgImage,shape))return fail("Persisted ordinary SVG outline is uneven");
    }
    const auto previous=shape->transform();shape->setTransform(QTransform().scale(3,1));UBApplication::undoStack->push(new UBGraphicsItemTransformUndoCommand(shape,shape->pos(),previous,shape->zValue()));UBApplication::undoStack->undo();
    if(shape->transform()!=previous||!uniform(render(scene),shape))return fail("Shape resize undo lost its outline");UBApplication::undoStack->redo();if(!uniform(render(scene),shape))return fail("Shape resize redo lost its outline");
    auto stretched=render(scene);stretched.save(output.filePath("shape-outline-window.png"));manager->persistDocumentScene(doc,scene,0,true,true);
    old.open(QIODevice::ReadOnly);if(old.readAll()!=originalBytes||shape->uuid()==sharedId)return fail("Resizing changed a shared shape asset");old.close();
    auto fresh=UBSvgSubsetAdaptor::loadScene(doc,0);UBGraphicsSvgItem *reopened=nullptr;for(auto item:fresh->items())if(auto svg=dynamic_cast<UBGraphicsSvgItem*>(item);svg&&svg->isTeachingShape())reopened=svg;
    if(!reopened||!uniform(render(fresh),reopened))return fail("Reopening lost uniform shape outlines");
    if(qEnvironmentVariable("TEACHING_TEST_SKIP_PDF")!="1")for(bool full:{false,true}){
        const QString file=output.filePath(full?"pdf-uniform-shape-full.pdf":"pdf-uniform-shape-simple.pdf");UBExportPDF simple;UBExportFullPDF merged;UBExportAdaptor *exporter=full?static_cast<UBExportAdaptor*>(&merged):static_cast<UBExportAdaptor*>(&simple);exporter->setPageSelection({0});if(!exporter->persistsDocument(doc,file))return fail("Uniform shape PDF export failed");
        auto pdf=PDFRenderer::rendererForUuid(QUuid::createUuid(),file,true);pdf->attach();if(!pdf->isValid()){pdf->detach();return fail("Uniform shape PDF is unreadable");}pdf->setDPI(qRound(72*800/pdf->pointSizeF(1).width()));QImage image(800,600,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter p(&image);pdf->render(&p,1,false);p.end();pdf->detach();if(!uniform(image,shape))return fail("PDF export stretched the shape outline");
    }
    std::unique_ptr<UBItem> copied(shape->deepCopy());
    auto copiedShape=dynamic_cast<UBGraphicsSvgItem*>(copied.get());
    if(!copiedShape||copiedShape->sceneTransform()!=shape->sceneTransform()||copiedShape->fileData()!=shape->fileData())return fail("Copying a shape lost its transformation or outline");
    board->setActiveDocumentScene(manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Native drawing checks",true),0);
    window->setProperty("lessonControlsAndShapesChecked",true);
    return true;
}

bool checkDocumentThumbnails(QString *error)
{
    auto manager=UBPersistenceManager::persistenceManager();
    auto doc=manager->createNewDocument(UBPersistenceManager::myDocumentsName,"Thumbnail loading regression",false);
    if(!doc){*error="Cannot create thumbnail regression lesson";return false;}
    for(int i=0;i<3;++i){
        auto page=manager->createDocumentSceneAt(doc,i,false);
        manager->persistDocumentScene(doc,page,i,false,true);
        QFile::remove(UBThumbnailAdaptor::thumbnailUrl(doc,i).toLocalFile());
    }
    UBApplication::applicationController->showDocument();
    // Force the loader's in-flight window: all paths can be dequeued while
    // none of their results is ready, even for a small three-page lesson.
    qputenv("TEACHING_THUMBNAIL_TEST_DELAY_MS","120");
    UBApplication::documentController->selectDocument(doc);
    auto widget=UBApplication::mainWindow->findChild<UBDocumentThumbnailWidget*>("thumbnailWidget");
    if(!widget||!widget->document()||widget->document()->proxy()!=doc){qunsetenv("TEACHING_THUMBNAIL_TEST_DELAY_MS");*error="Documents did not select the three-page lesson";return false;}
    auto thumbnails=widget->document()->thumbnailScene();
    QElapsedTimer timer;timer.start();
    int visible=0;
    while(timer.elapsed()<3500){
        QApplication::processEvents();visible=0;
        for(auto candidate:thumbnails->items())if(auto thumb=dynamic_cast<UBThumbnail*>(candidate);thumb&&!thumb->pixmap().isNull())++visible;
        if(visible==3)break;
        QThread::msleep(15);
    }
    qunsetenv("TEACHING_THUMBNAIL_TEST_DELAY_MS");
    const auto output=QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir();
    UBApplication::mainWindow->grab().save(output.filePath("documents-thumbnails-window.png"));
    if(visible!=3||thumbnails->thumbnailCount()!=3){*error=QString("Documents loaded %1 of 3 thumbnails after %2 ms (pages=%3, slots=%4)").arg(visible).arg(timer.elapsed()).arg(doc->pageCount()).arg(thumbnails->thumbnailCount());return false;}
    for(int i=0;i<3;++i)if(!QFileInfo::exists(UBThumbnailAdaptor::thumbnailUrl(doc,i).toLocalFile())){*error=QString("Page %1 thumbnail was not generated").arg(i+1);return false;}
    const auto thumb=thumbnails->thumbnailAt(0);
    const auto savedPixmap=thumb->pixmap();
    QPixmap darkPixmap(savedPixmap.size());darkPixmap.fill(Qt::black);
    thumb->setPixmap(darkPixmap);
    thumbnails->arrangeThumbnails(0,1);
    widget->viewport()->update();QApplication::processEvents();
    const auto screenPoint=widget->mapFromScene(thumb->mapToScene(thumb->boundingRect().center()));
    const auto screenImage=widget->viewport()->grab().toImage();
    if(!screenImage.rect().contains(screenPoint)){*error="Thumbnail preview is outside the Documents viewport";return false;}
    const auto screenPixel=screenImage.pixelColor(screenPoint);
    if(screenPixel.red()>150||screenPixel.green()>150||screenPixel.blue()>150){*error=QString("Dark thumbnail preview is hidden in Documents (%1,%2,%3)").arg(screenPixel.red()).arg(screenPixel.green()).arg(screenPixel.blue());return false;}
    thumb->setPixmap(savedPixmap);
    // Re-enter Documents and select the lesson again; cached pages must remain.
    UBApplication::applicationController->showBoard();
    UBApplication::applicationController->showDocument();
    UBApplication::documentController->selectDocument(doc);
    QElapsedTimer reopenTimer;reopenTimer.start();int reopened=0;
    while(reopenTimer.elapsed()<3500){
        QApplication::processEvents();reopened=0;
        if(widget->document())for(auto candidate:widget->document()->thumbnailScene()->items())if(auto thumb=dynamic_cast<UBThumbnail*>(candidate);thumb&&!thumb->pixmap().isNull())++reopened;
        if(reopened==3)break;
        QThread::msleep(15);
    }
    if(reopened!=3){*error=QString("Documents reopened with %1 of 3 thumbnails").arg(reopened);return false;}
    UBApplication::mainWindow->setProperty("documentsThumbnailsChecked",true);
    return true;
}

bool checkPdfSelection(QString *error)
{
    const QDir output = QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir();
    const QString fixture = output.filePath("pdf-original.pdf");
    {
        QPdfWriter writer(fixture);
        writer.setPdfVersion(QPagedPaintDevice::PdfVersion_1_4);
        writer.setResolution(72); writer.setPageMargins(QMarginsF());
        QPainter painter;
        for (int i = 0; i < 8; ++i) {
            writer.setPageSize(QPageSize(QSizeF(400 + i * 20, 300), QPageSize::Point));
            if (i == 0) painter.begin(&writer); else writer.newPage();
            painter.fillRect(QRect(10,10,20,20), Qt::blue);
            painter.drawText(QPoint(20,70), QString("PDF ORIGINAL PAGE %1").arg(i+1));
        }
        painter.end();
    }
    auto manager = UBPersistenceManager::persistenceManager();
    auto doc = manager->createNewDocument(UBPersistenceManager::myDocumentsName, "PDF selection regression", false);
    if (!doc) { *error = "Cannot create PDF test document"; return false; }
    const QUuid uuid = QUuid::createUuid();
    QDir().mkpath(doc->persistencePath() + "/objects");
    if (!QFile::copy(fixture, doc->persistencePath() + "/objects/" + uuid.toString() + ".pdf")) {
        *error = "Cannot copy PDF fixture"; return false;
    }
    UBImportPDF importer;
    const auto imported = importer.import(uuid, fixture);
    if (imported.size() != 8) { *error = "PDF fixture import failed"; return false; }
    for (int i = 0; i < 8; ++i) {
        auto page = manager->createDocumentSceneAt(doc, i, false);
        importer.placeImportedItemToScene(page, imported[i]);
        auto mark = new UBGraphicsSvgItem(QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\"><rect width=\"20\" height=\"20\" fill=\"red\"/></svg>"));
        const qreal scale = page->nominalSize().width() / qreal(400 + i * 20);
        mark->setScale(scale);
        mark->setPos(page->normalizedSceneRect().topLeft() + QPointF(60*scale,10*scale));
        page->addItem(mark);
        manager->persistDocumentScene(doc, page, i, false, true);
    }
    UBApplication::applicationController->showDocument();
    UBApplication::documentController->selectDocument(doc);
    UBApplication::mainWindow->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("mathscrap-documents-window.png"));
    QCoreApplication::processEvents();
    auto thumbnails = UBApplication::mainWindow->findChild<UBDocumentThumbnailWidget*>("thumbnailWidget");
    UBExportFullPDF *exporter = nullptr;
    for (auto adaptor : UBDocumentManager::documentManager()->supportedExportAdaptors())
        if (auto pdf = qobject_cast<UBExportFullPDF*>(adaptor)) exporter = pdf;
    if (!thumbnails || !exporter || !exporter->associatedAction()) { *error = "Documents export UI unavailable"; return false; }
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    UBSettings::settings()->pdfResolution->setInt(96);
    auto verify = [error](const QString &file, const QList<int> &expected) {
        auto renderer = PDFRenderer::rendererForUuid(QUuid::createUuid(), file, true);
        renderer->attach();
        bool good = renderer->isValid() && renderer->pageCount() == expected.size();
        qWarning() << "Teaching PDF verification" << file << renderer->isValid() << renderer->pageCount() << expected;
        renderer->setDPI(72);
        for (int i = 0; good && i < expected.size(); ++i) {
            good = qAbs(renderer->pointSizeF(i+1).width() - (400 + expected[i]*20)) < 3;
            QImage image(600,400,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::white);
            QPainter painter(&image); renderer->render(&painter, i+1, false); painter.end();
            const auto blue = image.pixelColor(20,20), red = image.pixelColor(70,20);
            good = good && blue.blue() > 200 && blue.red() < 60 && red.red() > 200 && red.blue() < 60;
            if (!good) qWarning() << "Teaching PDF mismatch page" << i << renderer->pointSizeF(i+1) << blue << red;
        }
        renderer->detach();
        if (!good) *error = "PDF page count/order/background/annotation mismatch: " + file;
        return good;
    };
    const QList<QList<int>> selections = {{5,2,4,3}, {}, {4}};
    const QList<QList<int>> expected = {{2,3,4,5}, {0,1,2,3,4,5,6,7}, {4}};
    for (bool merge : {true, false}) {
        UBSettings::settings()->pdfUsePDFMerger->setBool(merge);
        for (int test = 0; test < selections.size(); ++test) {
            thumbnails->clearSelection();
            for (int index : selections[test]) thumbnails->selectItemAt(index, true);
            UBApplication::documentController->pageSelectionChanged();
            if (thumbnails->document()->proxy() != doc || !exporter->associatedAction()->isEnabled()) {
                *error = QString("PDF test selection unavailable: correct document=%1, enabled=%2, pages=%3, selected=%4")
                    .arg(thumbnails->document()->proxy() == doc)
                    .arg(exporter->associatedAction()->isEnabled()).arg(doc->pageCount()).arg(thumbnails->selectedItems().size());
                return false;
            }
            qWarning() << "Teaching PDF export" << merge << test << doc->pageCount() << thumbnails->selectedItems().size();
            const QString file = output.filePath(QString("pdf-%1-%2.pdf").arg(merge ? "merge" : "render").arg(test));
            QFile::remove(file);
            QTimer dialogTimer;
            QObject::connect(&dialogTimer, &QTimer::timeout, [file] {
                for (auto widget : QApplication::topLevelWidgets())
                    if (auto dialog = qobject_cast<QFileDialog*>(widget); dialog && dialog->isVisible()) {
                        const QFileInfo target(file);
                        dialog->setDirectory(target.absolutePath());
                        dialog->selectFile(target.fileName());
                        if (auto edit = dialog->findChild<QLineEdit*>("fileNameEdit")) edit->setText(target.fileName());
                        qWarning() << "Teaching save dialog files" << dialog->selectedFiles();
                        QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
                    }
            });
            dialogTimer.start(50);
            bool triggered = false;
            auto connection = QObject::connect(exporter->associatedAction(), &QAction::triggered, [&triggered] { triggered = true; });
            exporter->associatedAction()->trigger();
            QObject::disconnect(connection);
            qWarning() << "Teaching export action triggered" << triggered;
            dialogTimer.stop();
            if (!verify(file, expected[test])) return false;
        }
    }
    QString invalidFolder;
    QTemporaryDir occupied;
    QFile existing(occupied.filePath("keep.txt")); existing.open(QIODevice::WriteOnly); existing.write("keep"); existing.close();
    if (UBSettings::validateDocumentDirectory(UBSettings::userDocumentDirectory(), occupied.path(), true, &invalidFolder)
        || UBSettings::validateDocumentDirectory(UBSettings::userDocumentDirectory(), UBSettings::userDocumentDirectory(), true, &invalidFolder)
        || !QFile::exists(existing.fileName())) {
        *error = "Unsafe document folder was accepted"; return false;
    }
    bool folderUi = false;
    QTimer preferencesTimer;
    QObject::connect(&preferencesTimer, &QTimer::timeout, [&folderUi] {
        for (auto window : QApplication::topLevelWidgets()) {
            auto dialog = qobject_cast<QDialog*>(window);
            if (!dialog || !dialog->isVisible()) continue;
            auto path = dialog->findChild<QLineEdit*>("documentStoragePath");
            auto tab = dialog->findChild<QWidget*>("documentsStorageTab");
            if (!path || !tab) continue;
            folderUi = path->isReadOnly() && !path->text().isEmpty()
                && dialog->findChild<QPushButton*>("browseDocumentStorage");
            for (auto tabs : dialog->findChildren<QTabWidget*>())
                if (tabs->indexOf(tab) >= 0) tabs->setCurrentWidget(tab);
            dialog->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("preferences-window.png"));
            dialog->accept();
        }
    });
    preferencesTimer.start(50);
    UBApplication::mainWindow->actionPreferences->trigger();
    preferencesTimer.stop();
    if (!folderUi) { *error = "Documents folder preference unavailable"; return false; }
    UBExportPDF simple;
    simple.setPageSelection({6,1,6});
    const QString file = output.filePath("pdf-noncontiguous.pdf");
    if (!simple.persistsDocument(doc, file) || !verify(file, {1,6})) return false;
    return true;
}


// A bounded workload: the same three pages, PDF asset and undo budget every cycle.
// Samples are taken only after content, history and deferred deletes are cleared.
#ifdef Q_OS_WIN
QJsonObject inspectTeachingHeaps()
{
    // No Qt calls or allocation while a heap is locked. Enumerate into stack counters.
    HANDLE heaps[256] = {};
    const DWORD heapCount = GetProcessHeaps(256, heaps);
    quint64 busyBytes = 0, busyBlocks = 0, freeBytes = 0;
    int completed = 0, failed = 0;
    const DWORD available = heapCount <= 256 ? heapCount : 0;
    for (DWORD i = 0; i < available; ++i) {
        if (!HeapLock(heaps[i])) { ++failed; continue; }
        PROCESS_HEAP_ENTRY entry = {};
        while (HeapWalk(heaps[i], &entry)) {
            if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) {
                busyBytes += entry.cbData; ++busyBlocks;
            } else if (!(entry.wFlags & (PROCESS_HEAP_REGION | PROCESS_HEAP_UNCOMMITTED_RANGE))) {
                freeBytes += entry.cbData;
            }
        }
        const DWORD walkError = GetLastError();
        const BOOL unlocked = HeapUnlock(heaps[i]);
        if (walkError == ERROR_NO_MORE_ITEMS && unlocked) ++completed; else ++failed;
    }
    quint64 privateCommit = 0, privateReserve = 0, mappedCommit = 0;
    quintptr address = 0;
    MEMORY_BASIC_INFORMATION region = {};
    while (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region))) {
        if (region.Type == MEM_PRIVATE) {
            if (region.State == MEM_COMMIT) privateCommit += region.RegionSize;
            else if (region.State == MEM_RESERVE) privateReserve += region.RegionSize;
        } else if (region.State == MEM_COMMIT && region.Type == MEM_MAPPED) mappedCommit += region.RegionSize;
        const quintptr next = reinterpret_cast<quintptr>(region.BaseAddress) + region.RegionSize;
        if (next <= address) break;
        address = next;
    }
    return QJsonObject{{"heapBusyBytes", double(busyBytes)}, {"heapBusyBlocks", double(busyBlocks)},
        {"heapFreeBytes", double(freeBytes)}, {"heapsReported", int(heapCount)},
        {"heapsWalked", completed}, {"heapsFailed", failed},
        {"heapEnumerationComplete", heapCount > 0 && heapCount <= 256 && failed == 0},
        {"virtualPrivateCommitted", double(privateCommit)}, {"virtualPrivateReserved", double(privateReserve)},
        {"virtualMappedCommitted", double(mappedCommit)}};
}
#endif

bool checkMemoryCycles(QString *error)
{
#ifndef Q_OS_WIN
    *error = "Memory cycling requires Windows";
    return false;
#else
    const QString mode = qEnvironmentVariable("TEACHING_MEMORY_MODE", "full");
    if (!QStringList{"baseline", "ink", "pdf", "save", "full"}.contains(mode)) {
        *error = "Unknown memory workload mode"; return false;
    }
    const bool usePdf = mode == "pdf" || mode == "full";
    const bool useInk = mode == "ink" || mode == "full";
    const bool useSave = mode == "save" || mode == "full";
    bool repeatsOk = false;
    const int repeats = qEnvironmentVariable("TEACHING_MEMORY_REPEATS", "1").toInt(&repeatsOk);
    if (!repeatsOk || repeats < 1 || repeats > 8) { *error = "Invalid memory workload repeat count"; return false; }
    const int initialStrokes = teachingLiveStrokeCount();
    const qint64 initialPoints = teachingLiveStrokePointCount();
    const qint64 initialPolygons = teachingLivePolygonCount();
    auto board = UBApplication::boardController;
    auto manager = UBPersistenceManager::persistenceManager();
    const auto anchor = board->selectedDocument();
    const int anchorPage = board->activeSceneIndex();
    auto doc = manager->createNewDocument(UBPersistenceManager::myDocumentsName,
                                         "Memory regression fixture", true);
    if (!doc) { *error = "Cannot create memory fixture"; return false; }
    const QString path = doc->persistencePath() + "/objects";
    QDir().mkpath(path);
    const QUuid uuid = QUuid::createUuid();
    const QString pdf = path + "/" + uuid.toString() + ".pdf";
    if (usePdf) {
        QPdfWriter writer(pdf); writer.setResolution(72);
        QPainter painter(&writer);
        for (int page = 0; page < 3; ++page) {
            if (page) writer.newPage();
            painter.drawText(QPoint(40, 80), QString("Memory fixture page %1").arg(page));
        }
    }
    for (int page = 1; page < 3; ++page) manager->createDocumentSceneAt(doc, page, true);
    QFile samples(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("memory-samples.jsonl"));
    if (!samples.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = "Cannot write memory samples"; return false;
    }
    auto settle = [] {
        QElapsedTimer timer; timer.start();
        while (timer.elapsed() < 500) {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(10);
        }
    };
    for (int cycle = 0; cycle < 40; ++cycle) {
        for (int repeat = 0; repeat < repeats; ++repeat) {
            UBImportPDF importer;
            QList<UBGraphicsItem*> imported;
            if (usePdf) imported = importer.import(uuid, pdf);
            if (usePdf && imported.size() != 3) { *error = "Memory fixture PDF import failed"; return false; }
            for (int page = 0; page < 3; ++page) {
                board->setActiveDocumentScene(doc, page);
                auto scene = board->activeScene();
                if (usePdf) importer.placeImportedItemToScene(scene, imported[page]);
                scene->setURStackEnable(true);
                if (mode == "save") {
                    auto item = scene->addSvg(QUrl(), QPointF(0,0), QByteArray(
                        "<svg xmlns='http://www.w3.org/2000/svg' width='40' height='40'><rect width='40' height='40' fill='blue'/></svg>"));
                    if (!item) { *error = "Save-only fixture insertion failed"; return false; }
                }
                if (useInk) {
                auto dc = UBDrawingController::drawingController();
                dc->setStylusTool(UBStylusTool::Pen);
                dc->setPenColor(false, QColor(Qt::black), 0);
                dc->setColorIndex(0);
                dc->setLineWidthIndex(2);
                auto strokeCount = [scene] {
                    int count = 0;
                    for (auto item : scene->items())
                        if (dynamic_cast<UBGraphicsStrokesGroup*>(item)) ++count;
                    return count;
                };
                const int inkBefore = strokeCount();
                const int before = UBApplication::undoStack->index();
                const int detachedBeforeDrawing = scene->detachedRootCount();
                for (int stroke = 0; stroke < 30; ++stroke) {
                    scene->inputDevicePress(QPointF(-120, stroke * 4));
                    for (int x = -110; x <= 120; x += 10)
                        scene->inputDeviceMove(QPointF(x, stroke * 4));
                    scene->inputDeviceRelease();
                }
                if (scene->detachedRootCount() > detachedBeforeDrawing) {
                    *error = "Stroke simplification retained superseded input polygons"; return false;
                }
                const int inkAfter = strokeCount();
                if (inkAfter != inkBefore + 30 || UBApplication::undoStack->index() <= before) {
                    *error = QString("Memory workload cycle %1 page %2: strokes %3 -> %4, undo %5 -> %6")
                        .arg(cycle).arg(page).arg(inkBefore).arg(inkAfter)
                        .arg(before).arg(UBApplication::undoStack->index()); return false;
                }
                UBApplication::undoStack->undo();
                if (strokeCount() != inkAfter - 1) { *error = "Memory workload ink Undo failed"; return false; }
                UBApplication::undoStack->redo();
                if (strokeCount() != inkAfter) { *error = "Memory workload ink Redo failed"; return false; }
                auto renderInk = [scene] {
                    QImage image(320,180,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::white);
                    QPainter painter(&image);
                    const auto context = scene->renderingContext();
                    // Compare annotations independently of asynchronous PDF raster caches.
                    auto background = scene->backgroundObject();
                    const bool backgroundVisible = background && background->isVisible();
                    if (background) background->setVisible(false);
                    scene->setRenderingContext(UBGraphicsScene::NonScreen);
                    scene->render(&painter,QRectF(0,0,320,180),QRectF(-160,-30,320,180));
                    scene->setRenderingContext(context);
                    if (background) background->setVisible(backgroundVisible);
                    painter.end();
                    return image;
                };
                const auto inkBeforeErase = renderInk();
                const int beforeEraseUndo = UBApplication::undoStack->index();
                UBApplication::mainWindow->actionEraser->trigger();
                scene->inputDevicePress(QPointF(0, 0));
                // Multiple scrub segments exercise transient replacement fragments.
                for (int y = 10; y <= 120; y += 10) scene->inputDeviceMove(QPointF(0, y));
                scene->inputDeviceRelease();
                dc->setStylusTool(UBStylusTool::Pen);
                const auto inkAfterErase = renderInk();
                if (inkBeforeErase == inkAfterErase || UBApplication::undoStack->index() <= beforeEraseUndo) {
                    *error = "Scrub eraser did not change ink and history"; return false;
                }
                UBApplication::undoStack->undo();
                const auto inkAfterUndo = renderInk();
                if (inkAfterUndo != inkBeforeErase) {
                    const QDir diagnostics = QFileInfo(samples).dir();
                    inkBeforeErase.save(diagnostics.filePath("scrub-before.png"));
                    inkAfterErase.save(diagnostics.filePath("scrub-erased.png"));
                    inkAfterUndo.save(diagnostics.filePath("scrub-undo.png"));
                    *error = "Scrub eraser Undo changed original ink"; return false;
                }
                UBApplication::undoStack->redo();
                if (renderInk() != inkAfterErase) { *error = "Scrub eraser Redo changed clipped ink"; return false; }
                }
                if (useSave) {
                manager->persistDocumentScene(doc, scene, page, true, true);
                {
                    auto reopened = UBSvgSubsetAdaptor::loadScene(doc, page);
                    if (!reopened || reopened->items().isEmpty()) {
                        *error = "Memory workload could not reopen saved page"; return false;
                    }
                }
                }
                scene->clearContent();
                scene->clearContent(UBGraphicsScene::clearBackground);
                board->ClearUndoStack();
                if (useSave) manager->persistDocumentScene(doc, scene, page, true, true);
                // Return to the anchor; production scene-cache retention remains observable.
                board->setActiveDocumentScene(anchor, anchorPage);
                scene.reset();
                board->setActiveDocumentScene(doc, page, true);
            }
        }
        board->setActiveDocumentScene(anchor, anchorPage);
        board->ClearUndoStack();
        settle();
        PROCESS_MEMORY_COUNTERS_EX counters = {};
        counters.cb = sizeof(counters);
        DWORD handles = 0;
        if (!K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters))
            || !GetProcessHandleCount(GetCurrentProcess(), &handles)) {
            *error = "Windows memory counters unavailable"; return false;
        }
        int tracked = 0, detached = 0, visible = 0;
        for (int page = 0; page < 3; ++page) {
            auto cached = manager->getDocumentScene(doc, page);
            if (cached) {
                tracked += cached->trackedItemCount();
                detached += cached->detachedRootCount();
                visible += cached->items().size();
            }
        }
        QJsonObject sample{{"workloadRepeatsPerSample", repeats}, {"workloadCyclesCompleted", (cycle + 1) * repeats},
            {"pixmapCacheLimitKiB", QPixmapCache::cacheLimit()}, {"liveStrokes", teachingLiveStrokeCount()},
            {"liveStrokePoints", double(teachingLiveStrokePointCount())}, {"livePolygons", double(teachingLivePolygonCount())}, {"mode", mode}, {"timestampUtc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}, {"trackedGraphics", tracked}, {"detachedGraphicsRoots", detached},
            {"sceneItems", visible}, {"undoEntries", UBApplication::undoStack->count()},
            {"pdfRenderers", PDFRenderer::liveRendererCount()},
            {"pdfReferences", PDFRenderer::totalReferenceCount()}, {"cycle", cycle}, {"pid", int(GetCurrentProcessId())},
            {"privateBytes", double(counters.PrivateUsage)}, {"workingSetBytes", double(counters.WorkingSetSize)},
            {"handles", int(handles)}, {"gdiObjects", int(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS))},
            {"userObjects", int(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS))}};
        if (cycle == 0 || cycle == 4 || cycle == 19 || cycle == 39)
            sample["heapInspection"] = inspectTeachingHeaps();
        samples.write(QJsonDocument(sample).toJson(QJsonDocument::Compact) + '\n'); samples.flush();
        if (teachingLiveStrokeCount() != initialStrokes || teachingLiveStrokePointCount() != initialPoints
            || teachingLivePolygonCount() != initialPolygons) {
            *error = QString("Ink object lifetime regression at cycle %1: strokes=%2, points=%3, polygons=%4")
                .arg(cycle).arg(teachingLiveStrokeCount()).arg(teachingLiveStrokePointCount()).arg(teachingLivePolygonCount());
            return false;
        }
        const QString heapTool = qEnvironmentVariable("TEACHING_MEMORY_UMDH");
        if (!heapTool.isEmpty() && (cycle == 4 || cycle == 39)) {
            const QString snapshot = QFileInfo(samples).dir().filePath(cycle == 4 ? "heap-warm.txt" : "heap-final.txt");
            QProcess capture;
            capture.start(heapTool, QStringList{QString("-p:%1").arg(GetCurrentProcessId()), "-f:" + snapshot});
            if (!capture.waitForFinished(150000) || capture.exitStatus() != QProcess::NormalExit || capture.exitCode() != 0
                || !QFileInfo::exists(snapshot)) {
                capture.kill(); capture.waitForFinished(5000);
                *error = "UMDH snapshot failed: " + QString::fromLocal8Bit(capture.readAllStandardError()); return false;
            }
        }
    }
    // After the growth measurement, destroy only this run's generated fixture.
    // Weak probes do not extend scene lifetimes.
    QList<std::weak_ptr<UBGraphicsScene>> probes;
    for (int page = 0; page < 3; ++page)
        probes.append(manager->getDocumentScene(doc, page));
    const int refsBefore = PDFRenderer::totalReferenceCount();
    const int renderersBefore = PDFRenderer::liveRendererCount();
    manager->deleteDocument(doc);
    settle();
    // Allow ordinary queued cleanup after fixture destruction, without purging heaps.
    QElapsedTimer idle; idle.start();
    while (idle.elapsed() < 10000) settle();
    int survivingScenes = 0;
    for (const auto &probe : probes) if (!probe.expired()) ++survivingScenes;
    PROCESS_MEMORY_COUNTERS_EX after = {};
    after.cb = sizeof(after);
    const bool measured = K32GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&after), sizeof(after));
    QJsonObject teardown{{"liveStrokes", teachingLiveStrokeCount()},
        {"liveStrokePoints", double(teachingLiveStrokePointCount())}, {"livePolygons", double(teachingLivePolygonCount())},
        {"survivingFixtureScenes", survivingScenes},
        {"pdfReferencesBefore", refsBefore}, {"pdfReferencesAfter", PDFRenderer::totalReferenceCount()},
        {"pdfRenderersBefore", renderersBefore}, {"pdfRenderersAfter", PDFRenderer::liveRendererCount()},
        {"undoEntries", UBApplication::undoStack->count()}, {"memoryMeasured", measured},
        {"privateBytesAfter", double(after.PrivateUsage)}};
    teardown["heapAfterIdle"] = inspectTeachingHeaps();
    teardown["pixmapCacheLimitKiB"] = QPixmapCache::cacheLimit();
    const bool clearCache = qEnvironmentVariable("TEACHING_MEMORY_CLEAR_PIXMAP_CACHE") == "1";
    teardown["pixmapCacheClearRequested"] = clearCache;
    if (clearCache) {
        QPixmapCache::clear();
        settle();
        PROCESS_MEMORY_COUNTERS_EX uncached = {}; uncached.cb = sizeof(uncached);
        teardown["cacheClearMemoryMeasured"] = bool(K32GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&uncached), sizeof(uncached)));
        teardown["privateBytesAfterCacheClear"] = double(uncached.PrivateUsage);
        teardown["heapAfterCacheClear"] = inspectTeachingHeaps();
    }
    teardown["heapBeforeTrim"] = inspectTeachingHeaps();
    const bool trimRequested = qEnvironmentVariable("TEACHING_MEMORY_TRIM_HEAP") == "1";
    teardown["trimRequested"] = trimRequested;
    bool trimSupported = false, trimSucceeded = false;
    DWORD trimError = 0;
#ifdef HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION
    trimSupported = true;
    if (trimRequested) {
        HEAP_OPTIMIZE_RESOURCES_INFORMATION options = {};
        options.Version = HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION;
        trimSucceeded = HeapSetInformation(nullptr, HeapOptimizeResources, &options, sizeof(options));
        if (!trimSucceeded) trimError = GetLastError();
    }
#endif
    teardown["trimSupported"] = trimSupported;
    teardown["trimSucceeded"] = trimSucceeded;
    teardown["trimError"] = int(trimError);
    if (trimRequested && trimSucceeded) {
        settle();
        PROCESS_MEMORY_COUNTERS_EX trimmed = {}; trimmed.cb = sizeof(trimmed);
        teardown["trimMemoryMeasured"] = bool(K32GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&trimmed), sizeof(trimmed)));
        teardown["privateBytesAfterTrim"] = double(trimmed.PrivateUsage);
        teardown["heapAfterTrim"] = inspectTeachingHeaps();
    }
    QFile teardownFile(QFileInfo(samples).dir().filePath("memory-teardown-report.json"));
    if (!teardownFile.open(QIODevice::WriteOnly)) { *error = "Cannot write teardown report"; return false; }
    teardownFile.write(QJsonDocument(teardown).toJson());
    qWarning().noquote() << "Memory fixture teardown:" << QJsonDocument(teardown).toJson(QJsonDocument::Compact);
    return true;
#endif
}

bool checkGraphExport(QWebEngineView *view, QString *error)
{
    QTemporaryDir dir;
    if (!dir.isValid()) { *error = "Graph test directory unavailable"; return false; }
    const auto path = dir.filePath("graph.png");
    QApplication::clipboard()->clear();
    QEventLoop loop;
    QTimer poll;
    int saved = 0;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        auto dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (saved < 2 && dialog && dialog->acceptMode() == QFileDialog::AcceptSave) {
            const QString name = saved++ == 0 ? "graph.png" : "graph.svg";
            dialog->setDirectory(dir.path());
            dialog->selectFile(name);
            if (auto edit = dialog->findChild<QLineEdit*>("fileNameEdit")) edit->setText(name);
            qWarning() << "GraphDesk export destination" << dialog->selectedFiles();
            QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
        }
        if (QFileInfo::exists(path) && QApplication::clipboard()->mimeData()
            && QApplication::clipboard()->mimeData()->hasImage()) loop.quit();
    });
    QTimer::singleShot(15000, &loop, [&] {
        poll.stop();
        if (auto dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) dialog->reject();
        loop.quit();
    });
    poll.start(100);
    view->page()->runJavaScript(R"JS((async()=>{
        $('exportBtn').click();
        await $('pngBtn').onclick();
        await $('svgBtn').onclick();
        await $('copyBtn').onclick();
    })())JS");
    loop.exec();
    const QImage png(path);
    const auto copied = QApplication::clipboard()->image();
    if (png.isNull() || png.size() != copied.size()) {
        *error = QString("Graph Save As dialog=%1 PNG=%2 clipboard=%3").arg(saved).arg(png.width()).arg(copied.width());
        return false;
    }
    auto hasCurve = [](const QImage &image) {
        for (int y=0; y<image.height(); y+=2)
            for (int x=0; x<image.width(); x+=2) {
                const auto pixel = image.pixel(x,y);
                if (qRed(pixel)>200 && qGreen(pixel)<60 && qBlue(pixel)<60) return true;
            }
        return false;
    };
    QFile svg(dir.filePath("graph.svg"));
    if (!svg.open(QIODevice::ReadOnly) || !svg.readAll().contains("stroke-dasharray")) {
        *error = "Missing GraphDesk SVG or dashed curve"; return false;
    }
    if (!hasCurve(png) || !hasCurve(copied)) { *error = "Missing plotted curve in PNG or clipboard"; return false; }
    return true;
}

void finish(bool passed, const QString &detail) {
    const QString path = qEnvironmentVariable("TEACHING_SMOKE_REPORT");
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::WriteOnly)) { qApp->exit(19); return; }
    QString storageError;
    if (passed && !qEnvironmentVariable("TEACHING_TEST_RELOCATE_TO").isEmpty()) {
        passed = UBSettings::settings()->scheduleDocumentDirectoryChange(qEnvironmentVariable("TEACHING_TEST_RELOCATE_TO"),
            qEnvironmentVariable("TEACHING_TEST_RELOCATE_MODE") != "use", &storageError);
    }
    QJsonObject report;
    report["documentDirectory"] = UBSettings::userDocumentDirectory();
    report["pendingDocumentDirectory"] = UBSettings::settings()->pendingDocumentDirectory();
    report["storageError"] = storageError;
    report["passed"] = passed;
    report["detail"] = storageError.isEmpty() ? detail : storageError;
    report["qt"] = qVersion();
    report["formulaZoomRegressionChecked"] = UBApplication::mainWindow->property("formulaZoomRegressionChecked").toBool();
    report["preferencesRedesignChecked"] = UBApplication::mainWindow->property("preferencesRedesignChecked").toBool();
    report["selectionOriginChecked"] = UBApplication::mainWindow->property("selectionOriginChecked").toBool();
    report["exploratoryInteractionsChecked"] = UBApplication::mainWindow->property("exploratoryInteractionsChecked").toBool();
    report["pdfSelectionChecked"] = qEnvironmentVariable("TEACHING_TEST_SKIP_PDF") != "1";
    report["shapeToolbarChecked"] = UBApplication::mainWindow->property("shapeToolbarChecked").toBool();
    report["lessonControlsAndShapesChecked"] = UBApplication::mainWindow->property("lessonControlsAndShapesChecked").toBool();
    report["windowChromeChecked"] = UBApplication::mainWindow->property("windowChromeChecked").toBool();
    report["toolbarLayoutChecked"] = UBApplication::mainWindow->property("toolbarLayoutChecked").toBool();
    report["nativePenInjectionChecked"] = UBApplication::mainWindow->property("nativePenInjectionChecked").toBool();
    report["shapeThenFunctionsChecked"] = UBApplication::mainWindow->property("shapeThenFunctionsChecked").toBool();
    report["tabletMenusChecked"] = UBApplication::mainWindow->property("tabletMenusChecked").toBool();
    report["penTrayTabletChecked"] = UBApplication::mainWindow->property("penTrayTabletChecked").toBool();
    report["settingsToolbarChecked"] = UBApplication::mainWindow->property("paperInkChecked").toBool();
    report["documentsThumbnailsChecked"] = UBApplication::mainWindow->property("documentsThumbnailsChecked").toBool();
    file.write(QJsonDocument(report).toJson());
    file.close();
    qApp->exit(passed ? 0 : 18);
}
}
void scheduleTeachingSmokeTest(QObject *context)
{
    QTimer::singleShot(qEnvironmentVariable("TEACHING_MEMORY_ONLY") == "1" ? 480000 : 120000, context, [] { finish(false, "Native test timed out"); });
    QTimer::singleShot(7000, context, [] {
        qWarning("Teaching check: board initialized");
        auto board = UBApplication::boardController;
        if (!board || !board->activeScene() || !UBApplication::mainWindow) {
            finish(false, "Board failed to initialize"); return;
        }
        if (qEnvironmentVariable("TEACHING_MEMORY_ONLY") == "1") {
            QString detail;
            const bool passed = checkMemoryCycles(&detail);
            finish(passed, passed ? "Memory workload completed; see memory analysis for growth assessment" : detail);
            return;
        }
        if (qEnvironmentVariable("TEACHING_EXPLORE_ONLY") == "1") {
            QString detail;
            if (!checkExploratoryInteractions(&detail)) { finish(false, detail); return; }
            finish(true, "Exploratory pointer, object, tool, Undo/Redo and save/reopen checks passed");
            return;
        }
        QString chromeError;
        if (!checkWindowAndToolbar(&chromeError) || !checkLessonControlsAndShapes(&chromeError) || !checkShapeToolbar(&chromeError) || !checkPaperInk(&chromeError) || !checkShapeThenFunctions(&chromeError) || !checkPenTrayTablet(&chromeError) || !checkTabletMenus(&chromeError) || !checkCircleErase(&chromeError) || !checkEraseAll(&chromeError) || !checkPreferencesRedesign(&chromeError) || !checkSelectionOrigin(&chromeError)) { finish(false, chromeError); return; }
        if(!checkMathFormulae(&chromeError)){finish(false,chromeError);return;}
        if (!UBApplication::mainWindow->findChild<QAction*>("actionTeachingQuadratic")) { finish(false,"Quadratic formula action missing"); return; }
        UBQuadraticFormula::State example{1,6,7,0}, restored;
        auto first=UBQuadraticFormula::render(example);
        QDomDocument formulaDoc;formulaDoc.setContent(first);
        const auto formulaBox=formulaDoc.documentElement().attribute("viewBox").split(' ');
        const double formulaWidth=formulaBox.value(2).toDouble(),formulaHeight=formulaBox.value(3).toDouble();
        if (!UBQuadraticFormula::read(first,&restored) || restored.a!=1 || restored.b!=6 || restored.c!=7 || restored.step!=0
            || UBQuadraticFormula::stepAt(first,formulaWidth-80,formulaHeight-36)!=1) { finish(false,"Quadratic initial state or Next button invalid"); return; }
        const auto formulaOutput=QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir();
        for(int stage:{1,5}){
            example.step=stage;const auto data=UBQuadraticFormula::render(example);QSvgRenderer renderer(data);
            if(!renderer.isValid()||!data.contains("4(1)(7)")||!data.contains("denominator 2(1)")){finish(false,"Quadratic substitution notation or SVG invalid");return;}
            QFile svgFile(formulaOutput.filePath(QString("quadratic-stage-%1.svg").arg(stage)));svgFile.open(QIODevice::WriteOnly);svgFile.write(data);svgFile.close();
            QImage image(renderer.defaultSize()*2,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter painter(&image);renderer.render(&painter);painter.end();image.save(formulaOutput.filePath(QString("quadratic-stage-%1-window.png").arg(stage)));
        }
        example.step=5;
        auto finalFormula=UBQuadraticFormula::render(example);
        UBGraphicsSvgItem growingFormula(first);
        const qreal initialFormulaHeight=growingFormula.boundingRect().height();
        growingFormula.setTeachingSvg(finalFormula);
        if(growingFormula.boundingRect().height()<=initialFormulaHeight || qAbs(growingFormula.boundingRect().height()-growingFormula.renderer()->viewBoxF().height())>1){finish(false,"Quadratic page object squeezed growing working into old bounds");return;}
        if (!finalFormula.contains("-3 ± √2") || !finalFormula.contains("-1.586") || !finalFormula.contains("-4.414")
            || !UBQuadraticFormula::read(finalFormula,&restored) || restored.step!=5) { finish(false,"Quadratic exact or approximate roots invalid"); return; }
        if (!UBQuadraticFormula::render({1,0,1,5}).contains("No real roots") ||
            !UBQuadraticFormula::render({1,-2,1,5}).contains("One repeated root")) { finish(false,"Quadratic discriminant cases invalid"); return; }
        auto menuWrapper = UBApplication::mainWindow->findChild<QWidgetAction*>("teaching-presentation-actionMenu");
        auto menuButton = menuWrapper ? qobject_cast<QToolButton*>(menuWrapper->defaultWidget()) : nullptr;
        auto pageButton = UBApplication::mainWindow->findChild<QToolButton*>("teaching-actionPages");
        if (!menuButton || !menuButton->menu() || !menuButton->menu()->actions().contains(UBApplication::mainWindow->actionPreferences) || !pageButton) {
            finish(false, "Native toolbar menu/page controls were lost"); return;
        }
        const int oldPageCount = board->selectedDocument()->pageCount();
        auto pageWrapper = UBApplication::mainWindow->findChild<QWidgetAction*>("teaching-presentation-actionPages");
        if (!pageWrapper || pageWrapper->text().isEmpty() || menuWrapper->menu() != menuButton->menu()) {
            finish(false, "Toolbar overflow controls are unavailable"); return;
        }
        pageWrapper->trigger();
        if (board->selectedDocument()->pageCount() != oldPageCount + 1) {
            finish(false, "New Page toolbar behaviour was lost"); return;
        }
        const QString reportPath = qEnvironmentVariable("TEACHING_SMOKE_REPORT");
        UBApplication::mainWindow->grab().save(QFileInfo(reportPath).dir().filePath("lesson-window.png"));
        auto scene = board->activeScene();
        scene->setBackground(false, plain);
        auto dc = UBDrawingController::drawingController();
        dc->setPenColor(false, QColor(Qt::black), 0);
        dc->setMarkerColor(false, QColor(Qt::yellow), 0);
        auto stroke = [dc, scene](int tool, qreal y) {
            dc->setStylusTool(tool); dc->setColorIndex(0);
            scene->inputDevicePress(QPointF(-40,y));
            scene->inputDeviceMove(QPointF(0,y));
            scene->inputDeviceMove(QPointF(40,y));
            scene->inputDeviceRelease();
        };
        qWarning("Teaching check: draw strokes");
        stroke(UBStylusTool::Pen,0); stroke(UBStylusTool::Marker,0);
        stroke(UBStylusTool::Marker,40); stroke(UBStylusTool::Pen,40);
        qreal inkBottom = 1000000, markerTop = -1000000;
        int count = 0;
        for (auto item : scene->items()) if (auto group = dynamic_cast<UBGraphicsStrokesGroup*>(item)) {
            ++count;
            if (group->color().alpha() < 255) markerTop = qMax(markerTop,group->zValue());
            else inkBottom = qMin(inkBottom,group->zValue());
        }
        if (count < 4 || markerTop >= inkBottom) { finish(false,"Highlights must remain below ink"); return; }
        dc->setStylusTool(UBStylusTool::Selector);
        scene->clearSelection();
        QImage image(200,160,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::white);
        QPainter painter(&image);
        scene->render(&painter,QRectF(0,0,200,160),QRectF(-100,-60,200,160));
        painter.end();
        if (image.pixelColor(100,60).lightness() > 50 || image.pixelColor(100,100).lightness() > 50) {
            finish(false,"Highlighting obscured black ink"); return;
        }
        qWarning("Teaching check: shapes");
        const QByteArray shapeData = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"300\" height=\"300\" viewBox=\"0 0 300 300\"><metadata id=\"teaching-shape\">3</metadata><g stroke=\"black\" fill=\"none\" stroke-width=\"3\"><polygon points=\"150,12 288,288 12,288\"/></g></svg>";
        auto shape = scene->addSvg(QUrl(),QPointF(400,0),shapeData);
        if (!shape || !shape->isTeachingShape() || shape->childItems().size() < 3) {
            finish(false,"Triangle editing handles were not created"); return;
        }
        const auto before = shape->fileData();
        auto edited = before; edited.replace("150,12","180,22");
        shape->setTeachingSvg(edited); const auto after = shape->fileData(); shape->commitTeachingSvg(before);
        UBApplication::undoStack->undo();
        if (shape->fileData() != before) { finish(false,"Shape undo failed"); return; }
        UBApplication::undoStack->redo();
        if (shape->fileData() != after) { finish(false,"Shape redo failed"); return; }
        board->persistCurrentScene(false, true);
        board->setActiveDocumentScene(board->activeSceneIndex());
        if (UBSettings::settings()->penColors(false).size() < 10) { finish(false,"Ten colour palette unavailable"); return; }
        auto window = UBApplication::mainWindow;
        auto graphAction = window->findChild<QAction*>("actionTeachingGraphDesk");
        if (!graphAction) { finish(false,"GraphDesk toolbar action unavailable"); return; }
        qWarning("Teaching check: open GraphDesk");
        graphAction->trigger();
        auto tabs = window->teachingTabs();
        auto view = tabs->currentWidget()->findChild<QWebEngineView*>();
        if (!view) { finish(false,"GraphDesk tab was not created"); return; }
        QObject::connect(view,&QWebEngineView::loadFinished,view,[view](bool ok) {
            if (!ok) { finish(false,"GraphDesk resource failed to load"); return; }
            const QString script = R"JS((()=>{try{const p=project();p.plots=[
                {expr:'x^2',color:'#ff0000',show:true,dash:'solid',width:'2.5'},
                {expr:'2x+1',color:'#0000ff',show:true,dash:'dashed',width:'2.5'},
                {expr:'sin(x)',color:'#008000',show:true,dash:'solid',width:'2.5'},
                {expr:'-x+3',color:'#800080',show:true,dash:'solid',width:'2.5'}];
                importProject(p);validForExport();const svg=exportScene(scene(),'key').svg;
                importProject(JSON.parse(JSON.stringify(project())));
                return JSON.stringify({ok:project().plots.length===4&&svg===exportScene(scene(),'key').svg&&svg.includes('stroke-dasharray')});
                }catch(e){return JSON.stringify({ok:false,error:String(e)})}})())JS";
            view->page()->runJavaScript(script,[view](const QVariant &result) {
                UBApplication::mainWindow->grab().save(QFileInfo(qEnvironmentVariable("TEACHING_SMOKE_REPORT")).dir().filePath("graphdesk-window.png"));
                const auto report = QJsonDocument::fromJson(result.toString().toUtf8()).object();
                QTimer::singleShot(0, qApp, [view, report, result] {
                QString exportError;
                QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
                if (report.value("ok").toBool() && !checkGraphExport(view, &exportError)) {
                    finish(false, exportError); return;
                }
                if (report.value("ok").toBool() && !checkDocumentThumbnails(&exportError)) {
                    finish(false, exportError); return;
                }
                if (report.value("ok").toBool() && qEnvironmentVariable("TEACHING_TEST_SKIP_PDF") != "1" && !checkPdfSelection(&exportError)) {
                    finish(false, exportError); return;
                }
                finish(report.value("ok").toBool(), report.value("ok").toBool()
                    ? "Startup, ink/highlight layering and pixels, triangle undo/redo, ten swatches, GraphDesk Astra four-function export/restore, SVG file, PNG file and clipboard pixels, Documents PDF selection/all/single pages with both exporters, page order and original PDF/annotation pixels passed"
                    : "GraphDesk check failed: " + result.toString());
                });
            });
        });
    });
}
