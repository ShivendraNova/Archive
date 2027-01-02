#include <QtWidgets>
#ifndef Q_OS_WIN
#include <cstdio>
#include <fcntl.h>
#endif
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>
#endif

class Entry : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        if (treeWidget()->sortColumn()==1 || treeWidget()->sortColumn()==2)
            return data(treeWidget()->sortColumn(),Qt::UserRole).toLongLong()
                <other.data(treeWidget()->sortColumn(),Qt::UserRole).toLongLong();
        return QTreeWidgetItem::operator<(other);
    }
};

class Studio : public QWidget {
    QProcess job;
    QTreeWidget *files = new QTreeWidget;
    QLineEdit *search = new QLineEdit;
    QLabel *title = new QLabel, *status = new QLabel("Ready");
    QProgressBar *progress = new QProgressBar;
    QLabel *progressText = new QLabel("0%");
    QPushButton *stop = new QPushButton("Cancel");
    QDialog *extractDialog = nullptr;
    QProgressBar *extractProgress = nullptr;
    QLabel *extractStatus = nullptr;
    QAction *unlock = nullptr;
    QString folder;
    QLabel *summary=new QLabel;
    QAction *up=nullptr;
    QList<QAction*> actions;
    QString current, operation, destination, password, runningMessage;
    QStringList runningArgs;
    QByteArray outputBuffer, errorBuffer, progressTail;
    bool partial=false;
    bool closing=false, loaded=false;
    bool busy() const { return job.state()!=QProcess::NotRunning; }
    void controls(bool active) {
        for(int i=0;i<actions.size();++i)
            actions[i]->setEnabled(!active && (i<3 || loaded));
        stop->setVisible(active);
        stop->setEnabled(active);
        unlock->setEnabled(!active && !current.isEmpty());
        progress->setVisible(active);
        progressText->setVisible(active && operation=="x");
        search->setEnabled(!active && loaded);
    }
    void run(QStringList args, QString message) {
        operation=args.first();
        runningArgs=args;
        runningMessage=message;
        outputBuffer.clear();errorBuffer.clear();progressTail.clear();
        if(operation=="x"){progress->setRange(0,100);progress->setValue(0);progressText->setText("0%");}
        else progress->setRange(0,0);
        status->setText(message);
        controls(true);
        if(operation=="x" && !extractDialog){
            extractDialog=new QDialog(this);
            extractDialog->setWindowTitle("Extracting archive");
            extractDialog->setMinimumWidth(440);
            auto layout=new QVBoxLayout(extractDialog);
            auto source=new QLabel(QFileInfo(current).fileName(),extractDialog);
            source->setWordWrap(true);
            extractStatus=new QLabel("Extracting to " + QDir::toNativeSeparators(destination),extractDialog);
            extractStatus->setWordWrap(true);
            extractProgress=new QProgressBar(extractDialog);
            extractProgress->setRange(0,100);
            layout->addWidget(source);
            layout->addWidget(extractStatus);
            layout->addWidget(extractProgress);
            auto cancel=new QPushButton("Cancel",extractDialog);
            layout->addWidget(cancel,0,Qt::AlignRight);
            connect(cancel,&QPushButton::clicked,this,[this]{stop->click();extractStatus->setText("Stopping extraction...");});
            connect(extractDialog,&QDialog::rejected,this,[this]{if(busy() && operation=="x")stop->click();});
            extractDialog->show();
        }
#ifdef Q_OS_WIN
        job.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments){
            arguments->flags |= CREATE_NO_WINDOW;
        });
        job.start(QCoreApplication::applicationDirPath()+"/archive-engine.exe",args);
#else
        job.start(QCoreApplication::applicationDirPath()+"/archive-engine",args);
#endif
    }
    struct Record {
        QString path,modified,crc;
        qint64 size=0, packed=-1;
        bool dir=false;
    };
    QList<Record> records;
    QHash<QString,QList<int>> childrenByFolder;
    void populate(QString data) {

        records.clear();childrenByFolder.clear();
        QSet<QString> directories, explicitDirs;
        folder.clear();
        {QSignalBlocker block(search);search->clear();}
        qint64 total=0;
        Record rec;
        auto append=[this](const Record &r){
            childrenByFolder[r.path.left(r.path.lastIndexOf('/')+1)].append(records.size());
            records.append(r);
        };
        auto finishRecord=[&]{
            if(rec.path.isEmpty())return;
            total+=rec.size;
            if(rec.dir)explicitDirs.insert(rec.path);
            for(int i=rec.path.lastIndexOf('/');i>0;i=rec.path.lastIndexOf('/',i-1)){
                auto parent=rec.path.left(i);
                if(directories.contains(parent))break;
                directories.insert(parent);
            }
            append(rec);
            rec={};
        };
        for(QStringView line:QStringView(data).tokenize(u'\n')){
            while(line.endsWith(u'\r'))line.chop(1);
            if(line.isEmpty()){finishRecord();continue;}
            if(line.startsWith(u"Path = "))rec.path=QDir::fromNativeSeparators(line.mid(7).toString());
            else if(line.startsWith(u"Size = "))rec.size=line.mid(7).toLongLong();
            else if(line.startsWith(u"Packed Size = "))rec.packed=line.mid(14).toLongLong();
            else if(line.startsWith(u"Modified = "))rec.modified=line.mid(11,16).toString();
            else if(line.startsWith(u"CRC = "))rec.crc=line.mid(6).toString();
            else if(line==u"Folder = +" || line.startsWith(u"Attributes = D"))rec.dir=true;
        }
        finishRecord();
        int count=records.size();
        for(auto name:directories)if(!explicitDirs.contains(name))append({name,{},{},0,-1,true});
        loaded=true;
        summary->setText(QString("%1 entries    |    %2 unpacked").arg(count).arg(QLocale().formattedDataSize(total)));
        status->setText("Ready");
        refresh();
    }
    void refresh(){
        files->clearSelection();
        const auto query=search->text();
        files->setColumnHidden(6,query.isEmpty());
        up->setEnabled(!folder.isEmpty() || !query.isEmpty());
        title->setText(QDir::toNativeSeparators(current+" / "+folder));
        files->setUpdatesEnabled(false);
        files->setSortingEnabled(false);
        files->clear();
        const auto fileIcon=style()->standardIcon(QStyle::SP_FileIcon);
        const auto folderIcon=style()->standardIcon(QStyle::SP_DirIcon);
        QLocale locale;
        auto showRow=[&](const Record &r){
            QFileInfo info(r.path);
            auto type=r.dir?QString("Folder"):info.suffix().isEmpty()?QString("File"):info.suffix().toUpper()+" file";
            auto row=new Entry(files,{info.fileName(),r.dir?"-":locale.formattedDataSize(r.size),
                r.dir||r.packed<0?"-":locale.formattedDataSize(r.packed),type,r.modified,r.crc,
                info.path()=="."?QString():info.path()});
            row->setData(0,Qt::UserRole,r.path);
            row->setData(0,Qt::UserRole+1,r.dir);
            row->setData(1,Qt::UserRole,r.size);
            row->setData(2,Qt::UserRole,r.packed);
            row->setIcon(0,r.dir?folderIcon:fileIcon);
            for(int col:{1,2})row->setTextAlignment(col,Qt::AlignRight|Qt::AlignVCenter);
        };
        if(query.isEmpty()){
            for(int index:childrenByFolder.value(folder))showRow(records.at(index));
        }else for(const auto &r:std::as_const(records))
            if(r.path.contains(query,Qt::CaseInsensitive))showRow(r);
        files->setSortingEnabled(true);
        files->setUpdatesEnabled(true);
        files->scrollToTop();
    }
    QString pending,member,here;
    bool asText=false,chooseApp=false,hexView=false;
    QTemporaryDir previews;
    void openMember(QTreeWidgetItem *item,bool text=false,bool choose=false,bool hex=false){
        if(!item || busy() || !loaded)return;
        if(item->data(0,Qt::UserRole+1).toBool()){
            folder=item->data(0,Qt::UserRole).toString()+"/";
            {QSignalBlocker block(search);search->clear();}refresh();return;
        }
        QString path=item->data(0,Qt::UserRole).toString();
        if(!previews.isValid() || QDir::isAbsolutePath(path) || path.contains(':') ||
           path.split('/').contains("..") || path.isEmpty()){
            status->setText("Cannot open this path in a temporary folder.");return;
        }
        member=path;asText=text;chooseApp=choose;hexView=hex;
        destination=previews.filePath(QUuid::createUuid().toString(QUuid::Id128));
        run({"x","-aos","-spd","-o"+destination,"--",current,member},"Opening file...");
    }
    void displayMember(){
        auto name=std::exchange(member,QString());
        QFileInfo info(QDir(destination).filePath(name));
        auto base=QFileInfo(destination).canonicalFilePath();
        auto path=info.canonicalFilePath();
        if(base.isEmpty() || !info.isFile() || info.isSymLink() || !path.startsWith(base+"/",Qt::CaseInsensitive)){
            status->setText("File unavailable. Extract it to inspect the archive.");return;
        }
        QString ext=info.suffix().toLower();
        auto chooseViewer=[&]{
#ifdef Q_OS_WIN
            auto native=QDir::toNativeSeparators(path);
            OPENASINFO request{reinterpret_cast<LPCWSTR>(native.utf16()),nullptr,OAIF_EXEC};
            auto result=SHOpenWithDialog(reinterpret_cast<HWND>(winId()),&request);
            status->setText(SUCCEEDED(result)?"Temporary copy. Use Save As to keep edits.":"No viewer selected.");
#else
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
#endif
        };
        if(chooseApp){chooseViewer();return;}
        if(hexView || asText){
            QFile f(path);
            if(!f.open(QIODevice::ReadOnly)){status->setText(f.errorString());return;}
            auto view=new QPlainTextEdit;
            view->setAttribute(Qt::WA_DeleteOnClose);
            view->setWindowTitle(info.fileName()+(f.size()>2097152?" - First 2 MiB":" - Archive"));
            view->setReadOnly(true);
            if(hexView){
                auto bytes=f.read(65536);
                QString lines;
                for(int i=0;i<bytes.size();i+=16)
                    lines+=QString("%1    %2\\n").arg(i,8,16,QChar('0')).arg(QString::fromLatin1(bytes.mid(i,16).toHex(' ')));
                view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
                view->setWindowTitle(info.fileName()+" - Hex preview (first 64 KiB)");
                view->setPlainText(lines);
            }else view->setPlainText(QString::fromUtf8(f.read(2097152)));
            view->resize(850,560);view->show();
            status->setText("Opened read-only preview");return;
        }
        if(QStringList{"exe","msi","bat","cmd","ps1","com","scr","vbs","js","hta","lnk","url","reg","jar","cpl","pif","wsf","scf","inf","application"}.contains(ext)){
            if(QMessageBox::question(this,"Open executable content",
                "This file may run commands on your computer. Open it with the default application?",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes){
                status->setText("Opening cancelled.");return;
            }
        }
        if(!QDesktopServices::openUrl(QUrl::fromLocalFile(path))){chooseViewer();return;}
        status->setText("Opened in the default app. Use Save As to keep edits.");
    }
    void publishHere(){
        auto parent=std::exchange(here,QString());
        QDir stage(destination);
        auto names=stage.entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
        for(auto n:names){
            if(QFileInfo::exists(QDir(parent).filePath(n))){
                status->setText("Name conflict. Files kept in "+destination);return;
            }
        }
        for(auto n:names){
            auto from=QDir::toNativeSeparators(stage.filePath(n));
            auto to=QDir::toNativeSeparators(QDir(parent).filePath(n));
#ifdef Q_OS_WIN
            if(!MoveFileW(reinterpret_cast<LPCWSTR>(from.utf16()),reinterpret_cast<LPCWSTR>(to.utf16()))){
#else
            if(renameat2(AT_FDCWD,QFile::encodeName(from),AT_FDCWD,QFile::encodeName(to),RENAME_NOREPLACE)!=0){
#endif
                status->setText("Move incomplete. Remaining files in "+destination);return;
            }
        }
        QDir().rmdir(destination);
        status->setText((partial?"Partial firmware extraction to ":"Extracted to ")+parent);
    }
    void finish(int code) {
        if(operation=="x" && extractDialog){
            extractDialog->close();
            extractDialog->deleteLater();
            extractDialog=nullptr;
            extractProgress=nullptr;
            extractStatus=nullptr;
        }
        outputBuffer+=job.readAllStandardOutput();
        errorBuffer+=job.readAllStandardError();
        QString data=QString::fromUtf8(outputBuffer);
        QString error=QString::fromUtf8(errorBuffer);
        if(closing){close();return;}
        if(code!=0 && code!=254 && operation!="a" &&
            (error.contains("password",Qt::CaseInsensitive) ||
             data.contains("password",Qt::CaseInsensitive))) {
            bool ok=false;
            QString entered=QInputDialog::getText(this,"Unlock archive",
                "Archive password",QLineEdit::Password,{},&ok);
            if(ok && !entered.isEmpty() && !entered.contains('\n') &&
                !entered.contains('\r') && entered.toUtf8().size()<=4096) {
                password=entered;
                run(runningArgs,runningMessage);
                return;
            }
            member.clear();here.clear();pending.clear();
            status->setText("Password required or incorrect.");
            controls(false);
            return;
        }
        if(code==0){
            if(operation=="a"){run({"l","-slt","-ba","--",current},"Reading archive...");return;}
            if(operation=="l"){
                partial=error.contains("ARCHIVE_PARTIAL");
                populate(data);
                if(partial){
                    summary->setText("Embedded data only | "+summary->text());
                    status->setText("Only part of the firmware is readable.");
                }
                controls(false);
                auto mode=std::exchange(pending,QString());
                if(mode=="--extract")extract();
                if(mode=="--named")quick->trigger();
                if(mode=="--here")unpackHere->trigger();
                if(mode=="--test")actions[4]->trigger();
                return;
            }
            else if(operation=="x" && !member.isEmpty())displayMember();
            else if(operation=="x" && !here.isEmpty())publishHere();
            else if(operation=="x") status->setText((partial?"Partial firmware extraction to ":"Extracted to ")+destination);
            else status->setText(partial?"Embedded data passed. Full firmware was not verified.":"Archive read test passed");
        } else if(code==254) status->setText(operation=="x"
            ?"Extraction cancelled. Destination is unchanged."
            :"Operation cancelled.");
        else {
            status->setText("Operation unsuccessful");
            QMessageBox::warning(this,"Archive",(!error.trimmed().isEmpty()?error:data).right(1200)
                +"\nCheck the format, available disk space and permissions. Use Unlock for encrypted archives.");
        }
        member.clear();here.clear();pending.clear();
        controls(false);
    }
    void selectPath(QString p) {
        loaded=false;
        records.clear();childrenByFolder.clear();
        password.clear();
        current=p;
        summary->clear();folder.clear();up->setEnabled(false);
        setWindowTitle(QFileInfo(p).fileName()+" - Archive");
        title->setText(QFileInfo(p).fileName());
        title->setToolTip(p);
        files->clear();
        search->clear();
    }
    void createArchive(QStringList inputs) {
        if(inputs.isEmpty())return;
        QStringList formats={"7z","zip","tar"};
        if(inputs.size()==1 && QFileInfo(inputs.first()).isFile()) formats<<"gz"<<"bz2"<<"xz";
        QDialog dialog(this);
        dialog.setWindowTitle("Create archive");
        QFormLayout form(&dialog);
        QComboBox format,level;
        format.addItems(formats);
        level.addItems({"0  Store","1  Fast","5  Balanced","7  High","9  Maximum"});
        level.setCurrentIndex(2);
        QLineEdit key,confirm;
        for(auto field:{&key,&confirm}){
            field->setEchoMode(QLineEdit::Password);
            field->setMaxLength(512);
        }
        key.setPlaceholderText("Optional");
        QCheckBox hidden("Encrypt file names"),solid("Solid compression");
        solid.setChecked(true);
        QSpinBox volume;
        volume.setRange(0,1048576);volume.setSuffix(" MiB");volume.setSpecialValueText("Single file");
        form.addRow("Format",&format);form.addRow("Compression",&level);
        form.addRow("Split volumes",&volume);
        form.addRow(&solid);form.addRow("AES-256 password",&key);
        form.addRow("Confirm password",&confirm);form.addRow(&hidden);
        connect(&format,&QComboBox::currentTextChanged,&dialog,[&](QString value){
            bool seven=value=="7z",secure=seven||value=="zip";
            for(auto field:{&key,&confirm}){field->clear();field->setEnabled(secure);}
            hidden.setChecked(false);hidden.setEnabled(seven);solid.setEnabled(seven);
            level.setEnabled(value!="tar");
            volume.setValue(0);volume.setEnabled(secure);
        });
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        form.addRow(&buttons);
        connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&]{
            if(key.text()!=confirm.text() || (hidden.isChecked() && key.text().isEmpty())){
                QMessageBox::warning(&dialog,"Archive","Enter matching passwords to enable encryption.");return;
            }
            dialog.accept();
        });
        if(!dialog.exec())return;
        QString fmt=format.currentText();
        QFileInfo first(inputs.first());
        QString out=QFileDialog::getSaveFileName(this,"Save new archive",first.absolutePath()+"/"+first.completeBaseName()+"."+fmt,"Archive (*."+fmt+")");
        if(out.isEmpty())return;
        if(!out.endsWith("."+fmt,Qt::CaseInsensitive))out+="."+fmt;
        if(QFileInfo::exists(out)){QMessageBox::warning(this,"Archive","Choose a new filename to avoid modifying an existing archive.");return;}
        for(auto &input:inputs)
            if(QFileInfo(input).isDir() && QDir::fromNativeSeparators(out).startsWith(QFileInfo(input).absoluteFilePath()+"/",Qt::CaseInsensitive)){
                QMessageBox::warning(this,"Archive","Save outside the source folder.");return;
            }
        if(volume.value() && !QDir(QFileInfo(out).absolutePath()).entryList({QFileInfo(out).fileName()+".*"},QDir::Files|QDir::Hidden|QDir::System).isEmpty()){
            QMessageBox::warning(this,"Archive","Choose a name without existing volumes.");return;
        }
        partial=false;
        selectPath(out);
        if(volume.value())current+=".001";
        password=key.text();
        QStringList args={"a"};
        if(fmt!="tar")args<<"-mx="+level.currentText().left(1);
        if(fmt=="7z")args<<(solid.isChecked()?"-ms=on":"-ms=off");
        if(volume.value())args<<QString("-v%1m").arg(volume.value());
        if(!password.isEmpty()){
            args<<"-p";
            if(fmt=="zip")args<<"-mem=AES256";
            if(hidden.isChecked())args<<"-mhe=on";
        }
        args<<"--"<<out;
        args.append(inputs);
        run(args,"Compressing...");
    }
    void extract() {
        destination=QFileDialog::getExistingDirectory(this,"Choose an empty output folder");
        if(destination.isEmpty())return;
        if(!QDir(destination).entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot).isEmpty()){
            QMessageBox::warning(this,"Archive","Choose an empty folder to avoid name conflicts.");return;
        }
        QStringList args={"x","-aos","-spd","-o"+destination,"--",current};
        for(auto item:files->selectedItems())args<<item->data(0,Qt::UserRole).toString();
        run(args,"Extracting...");
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if(!busy() && e->mimeData()->hasUrls())e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override {
        if(busy())return;
        QStringList paths;
        for(auto url:e->mimeData()->urls())if(url.isLocalFile())paths<<url.toLocalFile();
        if(paths.isEmpty())return;
        e->acceptProposedAction();
        if(paths.size()==1 && QFileInfo(paths.first()).isFile()) {
            auto answer=QMessageBox::question(this,"Dropped file","Open as an archive? Choose No to compress.",QMessageBox::Yes|QMessageBox::No|QMessageBox::Cancel);
            if(answer==QMessageBox::Cancel)return;
            if(answer==QMessageBox::Yes){openArchive(paths.first());return;}
        }
        createArchive(paths);
    }
    void closeEvent(QCloseEvent *e) override {
        if(busy()){closing=true;job.write("\x03",1);e->ignore();}
        else e->accept();
    }
public:
    QAction *quick=nullptr,*unpackHere=nullptr;
    void previewForTest(QTreeWidgetItem *row){openMember(row,true);}
    void shellCommand(QString mode,QString path){
        if(mode=="--pack"){createArchive({path});return;}
        pending=mode;openArchive(path);
    }
    void openArchive(QString p){
        if(p.isEmpty() || busy())return;
        selectPath(p);
        run({"l","-slt","-ba","--",p},"Reading archive...");
    }
    Studio(){
        setWindowTitle("Archive | ShivendraNova");
        setAcceptDrops(true);
        resize(1300,760);
        setMinimumSize(880,540);
        const QString baseStyle=QStringLiteral(R"(
            QWidget {background:#19191d;color:#f4f3fa;font:10pt 'Segoe UI';}
            QMenuBar,QMenu,QHeaderView::section {background:#25252b;}
            QMenuBar::item {padding:4px 10px;}
            QMenuBar::item:selected,QMenu::item:selected,QToolButton:hover {background:#39394a;}
            QToolBar {border:0;padding:4px;background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #302e39,stop:1 #1c1c21);}
            QToolButton {background:transparent;min-width:65px;padding:5px;border-radius:6px;}
            QToolButton:disabled {color:#9796a3;}
            QLineEdit,QLabel#path,QPushButton {border:1px solid #474650;background:#151519;padding:5px;}
            QHeaderView::section,QTreeWidget::item {border:0;border-right:1px solid #38383f;padding:5px;}
            QTreeWidget {border:0;background:#1d1d21;alternate-background-color:#202025;}
            QTreeWidget::item:selected {background:#204564;color:white;}
            QProgressBar {max-height:6px;}
            QProgressBar::chunk {background:#73bfff;}
            QLabel {padding:4px;}
        )");
        const QMap<QString,QStringList> themes{
            {"Midnight Glass",{"#080b14","#101827","#294561","#68e1ff","#13496a"}},
            {"Black Gold",{"#0e0d0b","#1e1a14","#504332","#ffd881","#715127"}},
            {"Aurora",{"#0c0a18","#1b172d","#393560","#8ef5d0","#49378d"}},
            {"Obsidian 3D",{"#0c0d11","#17191f","#363943","#77baff","#204564"}},
            {"Amethyst 3D",{"#100e19","#1f192e","#48355c","#ddacff","#623884"}},
            {"Ocean 3D",{"#07131e","#102435","#25516a","#66deff","#145575"}},
            {"Emerald 3D",{"#091714","#112721","#255347","#69f0bd","#156247"}},
            {"Copper 3D",{"#19120f","#2c201b","#624231","#ffbc80","#77432c"}}
        };
        auto applyTheme=[this,baseStyle,themes](QString name){
            const auto c=themes.value(name);
            QString sheet=baseStyle;
            sheet.replace("#19191d",c[0]).replace("#1d1d21",c[0]).replace("#202025",c[1])
                 .replace("#25252b",c[1]).replace("#302e39",c[2]).replace("#1c1c21",c[0])
                 .replace("#204564",c[4]).replace("#73bfff",c[3]).replace("#39394a",c[2]);
            sheet+=QString(R"(
                QToolButton {margin:2px;border:1px solid %1;border-top:1px solid %3;
                  border-bottom:3px solid #050509;border-radius:8px;
                  background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %1,stop:0.49 %2,stop:1 %4);}
                QToolButton:hover,QToolButton:focus {background:%1;border-color:%3;}
                QToolButton:pressed {background:%4;border-top:3px solid #050509;border-bottom:1px solid %1;}
                QToolButton:disabled {background:%2;border-color:%1;}
                QHeaderView::section {border-top:1px solid %1;border-bottom:1px solid %4;}
                QLineEdit:focus {border:1px solid %3;}
                QProgressBar::chunk {background:%3;}
            )").arg(c[2],c[1],c[3],c[0]);
            sheet+=QString(R"(
                QTreeWidget::item:hover:!selected {background:%1;}
                QTreeWidget::item:selected {border-left:3px solid %2;}
                QLabel#path {color:%2;background:%3;border:1px solid %1;border-radius:5px;}
                QMenu {border:1px solid %1;padding:4px;}
                QMenu::item {padding:6px 28px 6px 12px;}
                QMenu::item:selected {background:%4;border-radius:4px;}
                QLineEdit {background:%3;border-radius:5px;selection-background-color:%4;}
            )").arg(c[2],c[3],c[0],c[4]);
            setStyleSheet(sheet);
        };
        QSettings prefs("ShivendraNova","Archive");
        auto chosen=prefs.value("theme","Midnight Glass").toString();
        if(!themes.contains(chosen))chosen="Obsidian 3D";
        applyTheme(chosen);
        auto layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);layout->setSpacing(1);
        auto menus=new QMenuBar;
        layout->setMenuBar(menus);
        auto file=menus->addMenu("&File"), commands=menus->addMenu("&Commands"),
             tools=menus->addMenu("&Tools"), view=menus->addMenu("&View"), help=menus->addMenu("&Help");
        auto themeMenu=view->addMenu("Theme");
        auto choices=new QActionGroup(this);
        for(const auto &name:themes.keys()){
            auto option=themeMenu->addAction(name);
            choices->addAction(option);option->setCheckable(true);option->setChecked(name==chosen);
            connect(option,&QAction::triggered,this,[applyTheme,name]{
                applyTheme(name);
                QSettings("ShivendraNova","Archive").setValue("theme",name);
            });
        }
        auto bar=new QToolBar;
        layout->addWidget(bar);
        bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        bar->setIconSize({38,38});
        auto icon=[](QString glyph,QColor color){
            QPixmap pix(96,96);pix.fill(Qt::transparent);
            QPainter painter(&pix);painter.setRenderHint(QPainter::Antialiasing);
            QLinearGradient glow(0,4,0,92);
            glow.setColorAt(0,color.lighter(145));glow.setColorAt(0.52,color);
            glow.setColorAt(1,color.darker(155));
            painter.setPen(QPen(color.lighter(155),2));painter.setBrush(glow);
            painter.drawRoundedRect(QRectF(6,6,84,84),20,20);
#ifdef Q_OS_WIN
            painter.setFont(QFont("Segoe MDL2 Assets",31));
#else
            painter.setFont(QFont("Sans",32));
            static const QMap<ushort,QString> symbols{{0xe8e5,"O"},{0xe710,"+"},{0xe8b7,"F"},{0xe896,"E"},{0xe73e,"T"},{0xe785,"K"},{0xe721,"?"},{0xe946,"i"},{0xe890,"V"}};
            glyph=symbols.value(glyph.front().unicode(),"A");

#endif
            painter.setPen(Qt::white);painter.drawText(pix.rect(),Qt::AlignCenter,glyph);
            return QIcon(pix);
        };
        auto add=[&](QMenu *menu,QString label,ushort symbol,QColor color,QString key,auto fn){
            auto action=bar->addAction(icon(QChar(symbol),color),label);
            menu->addAction(action);action->setShortcut(QKeySequence(key));
            connect(action,&QAction::triggered,this,fn);
            return action;
        };
        actions<<add(file,"Open",0xe8e5,"#367bdc","Ctrl+O",[this]{openArchive(QFileDialog::getOpenFileName(this,"Open archive"));});
        setWindowIcon(QIcon(":/src/archive.ico"));
        actions.first()->setIcon(windowIcon());
        actions<<add(file,"Add files",0xe710,"#208768","Ctrl+N",[this]{createArchive(QFileDialog::getOpenFileNames(this,"Choose files"));});
        actions<<add(file,"Add folder",0xe8b7,"#bc7823","Ctrl+Shift+N",[this]{auto p=QFileDialog::getExistingDirectory(this,"Choose folder");if(!p.isEmpty())createArchive({p});});
        file->addSeparator();file->addAction("Exit",this,&QWidget::close);
        bar->addSeparator();
        actions<<add(commands,"Extract To",0xe896,"#287fc9","Alt+E",[this]{extract();});
        actions<<add(commands,"Test",0xe73e,"#198863","Alt+T",[this]{run({"t","--",current},"Checking integrity...");});
        unlock=add(tools,"Unlock",0xe785,"#9758d4","Ctrl+U",[]{});
        actions<<add(tools,"Find",0xe721,"#337bb3","Ctrl+F",[this]{search->setFocus();search->selectAll();});
        actions<<add(tools,"Info",0xe946,"#6854bf","Alt+I",[this]{
            QMessageBox box(this);box.setWindowTitle("Archive information");box.setTextFormat(Qt::PlainText);
            box.setText(current+"\n"+summary->text()+"\nOn disk: "+QLocale().formattedDataSize(QFileInfo(current).size()));box.exec();
        });
        quick=commands->addAction("Extract to named folder",this,[this]{
            auto info=QFileInfo(current);
            auto path=info.absolutePath()+"/"+info.completeBaseName();
            if(QFileInfo::exists(path)){extract();return;}
            destination=path;
            QStringList args={"x","-aos","-spd","-o"+path,"--",current};
            for(auto item:files->selectedItems())args<<item->data(0,Qt::UserRole).toString();
            run(args,"Extracting...");
        },QKeySequence("Ctrl+E"));
        actions<<quick;
        unpackHere=commands->addAction("Extract Here",this,[this]{
            here=QFileInfo(current).absolutePath();
            destination=QDir(here).filePath("Extracted-"+QUuid::createUuid().toString(QUuid::Id128));
            QStringList args={"x","-aos","-spd","-o"+destination,"--",current};
            for(auto item:files->selectedItems())args<<item->data(0,Qt::UserRole).toString();
            run(args,"Extracting...");
        });
        actions<<unpackHere;
        auto openItem=commands->addAction("Open selected",this,[this]{openMember(files->currentItem());});
        auto preview=add(commands,"View",0xe890,"#227988","F3",[this]{openMember(files->currentItem(),true);});
        auto choose=commands->addAction("Open with...",this,[this]{openMember(files->currentItem(),false,true);});
        auto hex=commands->addAction("Hex preview",this,[this]{openMember(files->currentItem(),false,false,true);});
        actions<<openItem<<preview<<choose<<hex;
        actions<<commands->addAction("Copy selected paths",this,[this]{
            QStringList names;
            for(auto item:files->selectedItems())names<<item->data(0,Qt::UserRole).toString();
            if(!names.isEmpty())QApplication::clipboard()->setText(names.join('\n'));
        });
        files->setContextMenuPolicy(Qt::ActionsContextMenu);
        files->addActions({openItem,choose,preview,hex,actions[3],unpackHere,quick,actions.last(),actions[4]});
        actions<<tools->addAction("Calculate SHA-256",this,[this]{
            auto proc=new QProcess(this);
            connect(proc,&QProcess::finished,this,[this,proc](int code,QProcess::ExitStatus){
                QString output=QString::fromUtf8(proc->readAllStandardOutput());
                proc->deleteLater();
                auto match=QRegularExpression("(?im)^\\s*([a-f0-9]{64})\\s").match(output);
                if(code || !match.hasMatch()){QMessageBox::warning(this,"Archive","Checksum unavailable.");return;}
                QMessageBox box(this);box.setWindowTitle("SHA-256");box.setText(match.captured(1));
                box.setTextInteractionFlags(Qt::TextSelectableByMouse);box.exec();
            });
#ifdef Q_OS_WIN
            proc->start(QCoreApplication::applicationDirPath()+"/7z.exe",{"h","-scrcSHA256","-bd","--",current});
#else
            proc->start(QFileInfo::exists("/usr/bin/7zz")?"/usr/bin/7zz":"/usr/bin/7z",{"h","-scrcSHA256","-bd","--",current});
#endif
        });
#ifdef Q_OS_WIN
        for(QString program:{"7-Zip/7zFM.exe","WinRAR/WinRAR.exe"}){
            auto exe=qEnvironmentVariable("ProgramFiles")+"/"+program;
            if(!QFileInfo::exists(exe))continue;
            actions<<tools->addAction("Open in "+program.section('/',0,0),this,[this,exe]{
                if(!QProcess::startDetached(exe,{QFileInfo(current).absoluteFilePath()}))
                    QMessageBox::warning(this,"Archive","Unable to start the external archive manager.");
            });
        }
#endif
        view->addAction("Select all",files,&QTreeWidget::selectAll,QKeySequence::SelectAll);
        help->addAction("About Archive",this,[this]{QMessageBox::about(this,"Archive","Archive by ShivendraNova\nDouble-click folders to browse. Add creates a new archive. Extract To uses the selection or the entire archive.");});
        connect(unlock,&QAction::triggered,this,[this]{
            bool ok=false;
            QString entered=QInputDialog::getText(this,"Unlock archive",
                "Archive password",QLineEdit::Password,{},&ok);
            if(!ok || entered.isEmpty())return;
            if(entered.contains('\n') || entered.contains('\r') || entered.toUtf8().size()>4096){
                QMessageBox::warning(this,"Archive","Password must be one line and at most 4096 bytes.");return;
            }
            password=entered;
            loaded=false;files->clear();
            run({"l","-slt","-ba","--",current},"Unlocking archive...");
        });
        auto line=new QHBoxLayout;layout->addLayout(line);
        up=view->addAction("Parent folder",this,[this]{
            if(!search->text().isEmpty())search->clear();
            else {folder.chop(1);folder.truncate(folder.lastIndexOf('/')+1);refresh();}
        },QKeySequence("Alt+Up"));
        up->setEnabled(false);up->setIcon(style()->standardIcon(QStyle::SP_ArrowUp));
        auto back=new QToolButton;back->setDefaultAction(up);line->addWidget(back);
        title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        title->setObjectName("path");line->addWidget(title,1);
        search->setPlaceholderText("Find in archive");search->setClearButtonEnabled(true);
        line->addWidget(search);line->addWidget(stop);
        title->setTextFormat(Qt::PlainText);status->setTextFormat(Qt::PlainText);
        title->setText("Drop an archive here to browse, or drop files and folders to compress");

        files->setHeaderLabels({"Name","Size","Packed","Type","Modified","CRC32","Folder"});
        files->setColumnHidden(6,true);files->header()->setMinimumSectionSize(90);files->setRootIsDecorated(false);files->setAlternatingRowColors(true);
        files->setSelectionMode(QAbstractItemView::ExtendedSelection);
        files->setUniformRowHeights(true);
        files->header()->setStretchLastSection(false);
        files->header()->setSectionResizeMode(0,QHeaderView::Stretch);
        files->setColumnWidth(1,110);files->setColumnWidth(2,110);
        files->setColumnWidth(3,110);files->setColumnWidth(4,155);
        files->setColumnWidth(5,105);files->setColumnWidth(6,190);
        files->sortByColumn(0,Qt::AscendingOrder);
        layout->addWidget(files,1);
        progress->setTextVisible(false);
        auto progressRow=new QHBoxLayout;
        progressRow->addWidget(progress,1);progressRow->addWidget(progressText);
        layout->addLayout(progressRow);auto bottom=new QHBoxLayout;layout->addLayout(bottom);
        bottom->addWidget(status,1);bottom->addWidget(summary);
        connect(files,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *item){
            openMember(item);
        });
        connect(search,&QLineEdit::textChanged,this,[this]{if(loaded)refresh();});
        connect(files,&QTreeWidget::itemSelectionChanged,this,[this]{
            auto n=files->selectedItems().size();
            actions[3]->setText(n?QString("Extract (%1)").arg(n):"Extract all");
        });
        connect(stop,&QPushButton::clicked,this,[this]{
            stop->setEnabled(false);job.write("\x03",1);status->setText("Stopping...");
        });
        connect(&job,&QProcess::readyReadStandardOutput,this,[this]{
            QByteArray chunk=job.readAllStandardOutput();
            outputBuffer+=chunk;
            if(operation!="x")return;
            progressTail+=chunk;
            if(progressTail.size()>512)progressTail=progressTail.right(512);
            static const QRegularExpression percent(R"((?:^|[\r\n])\s*(\d{1,3})%)");
            auto matches=percent.globalMatch(QString::fromUtf8(progressTail));
            while(matches.hasNext()){
                int value=matches.next().captured(1).toInt();
                if(value<=100){progress->setValue(value);progressText->setText(QString::number(value)+"%");if(extractProgress)extractProgress->setValue(value);}
            }
        });
        connect(&job,&QProcess::readyReadStandardError,this,[this]{
            errorBuffer+=job.readAllStandardError();
        });
        QProcessEnvironment environment=QProcessEnvironment::systemEnvironment();
        environment.insert("ARCHIVE_PASSWORD_CHANNEL","1");
        job.setProcessEnvironment(environment);
        connect(&job,&QProcess::started,this,[this]{
            QByteArray secret=password.toUtf8();
            secret.append('\n');
            job.write(secret);
            std::fill(secret.begin(),secret.end(),0);
        });
        connect(&job,&QProcess::finished,this,[this](int code,QProcess::ExitStatus s){finish(s==QProcess::NormalExit?code:2);});
        connect(&job,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
            if(e==QProcess::FailedToStart){
                if(extractDialog){extractDialog->deleteLater();extractDialog=nullptr;extractProgress=nullptr;extractStatus=nullptr;}
                member.clear();here.clear();pending.clear();controls(false);
                status->setText("Missing archive engine. Extract the complete package.");
            }
        });
        controls(false);
    }
};

int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    Studio studio;
    studio.show();
#ifdef Q_OS_WIN
    const HWND window=reinterpret_cast<HWND>(studio.winId());
    const BOOL dark=TRUE;
    DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
#endif
    if(app.arguments().size()==3 && app.arguments()[1]=="--preview-test"){
        studio.openArchive(app.arguments()[2]);
        auto timer=new QTimer(&app);
        QObject::connect(timer,&QTimer::timeout,&app,[&,step=0]() mutable {
            auto tree=studio.findChild<QTreeWidget*>();
            if(step<2 && tree->topLevelItemCount()==1){
                ++step;
                studio.previewForTest(tree->topLevelItem(0));
            }
            for(auto window:QApplication::topLevelWidgets())
                if(auto text=qobject_cast<QPlainTextEdit*>(window))
                    app.exit(text->toPlainText()=="test"?0:6);
        });
        timer->start(100);
        QTimer::singleShot(10000,&app,[&]{app.exit(3);});
    } else if(app.arguments().size()==3 && app.arguments()[1]=="--smoke"){
        studio.openArchive(app.arguments()[2]);
        auto timer=new QTimer(&app);
        QObject::connect(timer,&QTimer::timeout,&app,[&]{
            auto tree=studio.findChild<QTreeWidget*>();
            if(tree && tree->topLevelItemCount()==1 && tree->topLevelItem(0)->text(0)=="Documents"){
                tree->itemActivated(tree->topLevelItem(0),0);
                if(tree->topLevelItemCount()==210){
                    auto search=studio.findChild<QLineEdit*>();
                    search->setText("file20999.txt");
                    bool found=tree->topLevelItemCount()==1 && tree->topLevelItem(0)->text(0)=="file20999.txt";
                    search->clear();
                    app.exit(found && tree->topLevelItemCount()==210?0:5);
                    return;
                }
                if(tree->topLevelItemCount()!=1 || tree->topLevelItem(0)->text(0)!="sample file.txt"){app.exit(4);return;}
                for(auto action:studio.findChildren<QAction*>())
                    if(action->text()=="Parent folder")action->trigger();
                app.exit(tree->topLevelItemCount()==1 && tree->topLevelItem(0)->text(0)=="Documents"?0:4);
                return;
            }
            if(tree && tree->topLevelItemCount()==1 && tree->topLevelItem(0)->text(0)=="sample file.txt") app.exit(0);
        });
        timer->start(100);
        QTimer::singleShot(15000,&app,[&]{app.exit(3);});
    } else if(app.arguments().size()==3){
        studio.shellCommand(app.arguments()[1],app.arguments()[2]);
    } else if(app.arguments().size()==2) studio.openArchive(app.arguments().last());
    return app.exec();
}
