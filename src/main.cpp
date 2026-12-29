#include <QtWidgets>

class Entry : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        if (treeWidget()->sortColumn()==1)
            return data(1,Qt::UserRole).toLongLong()<other.data(1,Qt::UserRole).toLongLong();
        return QTreeWidgetItem::operator<(other);
    }
};

class Studio : public QWidget {
    QProcess job;
    QTreeWidget *files = new QTreeWidget;
    QLineEdit *search = new QLineEdit;
    QLabel *title = new QLabel, *status = new QLabel("Ready");
    QProgressBar *progress = new QProgressBar;
    QPushButton *stop = new QPushButton("Cancel");
    QList<QPushButton*> actions;
    QString current, operation, destination;
    bool closing=false, loaded=false;
    bool busy() const { return job.state()!=QProcess::NotRunning; }
    void controls(bool active) {
        for(int i=0;i<actions.size();++i)
            actions[i]->setEnabled(!active && (i<3 || loaded));
        stop->setVisible(active);
        progress->setVisible(active);
        search->setEnabled(!active && loaded);
    }
    void run(QStringList args, QString message) {
        operation=args.first();
        status->setText(message);
        controls(true);
        job.start(QCoreApplication::applicationDirPath()+"/archive-engine.exe",args);
    }
    void populate(QString data) {
        files->setSortingEnabled(false);
        QMap<QString,QString> fields;
        qint64 total=0;
        data.append("\n\n");
        QTextStream lines(&data);
        while(!lines.atEnd()){
            QString line=lines.readLine();
            int sep=line.indexOf(" = ");
            if(sep>=0) fields[line.left(sep)]=line.mid(sep+3);
            if(!line.isEmpty()) continue;
            QString name=fields.value("Path");
            if(!name.isEmpty()){
                bool dir=fields.value("Folder")=="+" || fields.value("Attributes").startsWith('D');
                qint64 size=fields.value("Size").toLongLong();
                total+=size;
                QFileInfo info(name);
                auto *item=new Entry(files,QStringList{info.fileName(),dir?QString("-"):QLocale().formattedDataSize(size),
                    info.path()=="."?QString():info.path(),fields.value("Modified").left(16)});
                item->setData(1,Qt::UserRole,size);
                item->setData(0,Qt::UserRole,name);
                item->setIcon(0,style()->standardIcon(dir?QStyle::SP_DirIcon:QStyle::SP_FileIcon));
            }
            fields.clear();
        }
        files->setSortingEnabled(true);
        loaded=true;
        status->setText(QString("%1 entries    /    %2 uncompressed").arg(files->topLevelItemCount()).arg(QLocale().formattedDataSize(total)));
    }
    void finish(int code) {
        QString data=QString::fromUtf8(job.readAllStandardOutput());
        QString error=QString::fromUtf8(job.readAllStandardError());
        if(closing){close();return;}
        if(code==0){
            if(operation=="a"){openArchive(current);return;}
            if(operation=="l") populate(data);
            else if(operation=="x") status->setText("Extracted to "+destination);
            else status->setText("Integrity test passed");
        } else if(code==255) status->setText("Cancelled. Partial output may remain.");
        else {
            status->setText("Operation unsuccessful");
            QMessageBox::warning(this,"Archive",(!error.trimmed().isEmpty()?error:data).right(1200)
                +"\nCheck the format, available disk space and permissions. Password prompts are unsupported.");
        }
        controls(false);
    }
    void selectPath(QString p) {
        loaded=false;
        current=p;
        title->setText(QFileInfo(p).fileName());
        title->setToolTip(p);
        files->clear();
        search->clear();
    }
    void createArchive(QStringList inputs) {
        if(inputs.isEmpty())return;
        QStringList formats={"7z","zip","tar"};
        if(inputs.size()==1 && QFileInfo(inputs.first()).isFile()) formats<<"gz"<<"bz2"<<"xz";
        bool ok=false;
        QString fmt=QInputDialog::getItem(this,"Create archive","Format",formats,0,false,&ok);
        if(!ok)return;
        QString level="5";
        if(fmt!="tar"){
            auto choice=QInputDialog::getItem(this,"Compression","Compression level",{"1  Fast","5  Balanced","9  Maximum"},1,false,&ok);
            if(!ok)return;
            level=choice.left(1);
        }
        QFileInfo first(inputs.first());
        QString out=QFileDialog::getSaveFileName(this,"Save new archive",first.absolutePath()+"/"+first.completeBaseName()+"."+fmt,"Archive (*."+fmt+")");
        if(out.isEmpty())return;
        if(!out.endsWith("."+fmt,Qt::CaseInsensitive))out+="."+fmt;
        if(QFileInfo::exists(out)){QMessageBox::warning(this,"Archive","Choose a new filename to avoid modifying an existing archive.");return;}
        for(auto &input:inputs)
            if(QFileInfo(input).isDir() && QDir::fromNativeSeparators(out).startsWith(QFileInfo(input).absoluteFilePath()+"/",Qt::CaseInsensitive)){
                QMessageBox::warning(this,"Archive","Save outside the source folder.");return;
            }
        selectPath(out);
        QStringList args={"a"};
        if(fmt!="tar")args<<"-mx="+level;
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
    void openArchive(QString p){
        if(p.isEmpty() || busy())return;
        selectPath(p);
        run({"l","-slt","-ba","--",p},"Reading archive...");
    }
    Studio(){
        setWindowTitle("Archive  /  ShivendraNova");
        setAcceptDrops(true);
        resize(1040,680);
        setMinimumSize(800,480);
        setStyleSheet(R"(
            QWidget {background:#10151e;color:#e8eff8;font:10pt 'Segoe UI';}
            QLabel#brand {font-size:26px;font-weight:700;}
            QLabel#accent {color:#67e3c5;font-weight:600;}
            QPushButton,QLineEdit {background:#202b3c;border:1px solid #334154;border-radius:8px;padding:10px 16px;}
            QPushButton:hover {background:#344967;}
            QPushButton#primary {background:#66e2c3;color:#102720;font-weight:700;}
            QPushButton#primary:hover {background:#99f5dc;}
            QPushButton:disabled {color:#788598;}
            QTreeWidget {background:#151d29;alternate-background-color:#192331;border:1px solid #2e3949;border-radius:9px;outline:0;}
            QTreeWidget::item {padding:8px;}
            QTreeWidget::item:selected {background:#275552;color:white;}
            QHeaderView::section {background:#202b3c;color:#b7c6db;border:none;padding:10px;}
            QProgressBar {background:#28364c;border:none;max-height:4px;}
            QProgressBar::chunk {background:#66e2c3;}
        )");
        auto layout=new QVBoxLayout(this);
        layout->setContentsMargins(30,25,30,22);layout->setSpacing(16);
        auto top=new QHBoxLayout;
        auto brand=new QLabel("Archive");brand->setObjectName("brand");
        top->addWidget(brand);top->addStretch();top->addWidget(search);
        search->setPlaceholderText("Search names and folders");search->setMinimumWidth(260);
        layout->addLayout(top);
        auto bar=new QHBoxLayout;layout->addLayout(bar);
        auto add=[&](QString label,auto fn){
            auto b=new QPushButton(label);
            actions<<b;bar->addWidget(b);connect(b,&QPushButton::clicked,this,fn);
        };
        add("Open archive",[this]{openArchive(QFileDialog::getOpenFileName(this,"Open archive"));});
        actions.first()->setObjectName("primary");
        add("Pack files",[this]{createArchive(QFileDialog::getOpenFileNames(this,"Choose files"));});
        add("Pack folder",[this]{auto p=QFileDialog::getExistingDirectory(this,"Choose folder");if(!p.isEmpty())createArchive({p});});
        add("Extract all",[this]{extract();});
        add("Test",[this]{run({"t","--",current},"Checking integrity...");});
        bar->addStretch();bar->addWidget(stop);
        title->setTextFormat(Qt::PlainText);status->setTextFormat(Qt::PlainText);
        title->setText("Drop an archive here to browse, or drop files and folders to compress");
        title->setObjectName("accent");layout->addWidget(title);
        files->setHeaderLabels({"Name","Size","Folder","Modified"});
        files->setRootIsDecorated(false);files->setAlternatingRowColors(true);
        files->setSelectionMode(QAbstractItemView::ExtendedSelection);
        files->setUniformRowHeights(true);
        files->header()->setStretchLastSection(false);
        files->header()->setSectionResizeMode(0,QHeaderView::Stretch);
        files->setColumnWidth(1,125);files->setColumnWidth(2,190);files->setColumnWidth(3,165);
        files->sortByColumn(0,Qt::AscendingOrder);
        layout->addWidget(files,1);
        progress->setRange(0,0);layout->addWidget(progress);layout->addWidget(status);
        connect(files,&QTreeWidget::itemSelectionChanged,this,[this]{
            int count=files->selectedItems().size();
            actions[3]->setText(count?QString("Extract (%1)").arg(count):"Extract all");
        });
        connect(search,&QLineEdit::textChanged,this,[this](QString q){
            files->clearSelection();
            for(int i=0;i<files->topLevelItemCount();i++){
                auto item=files->topLevelItem(i);
                item->setHidden(!item->data(0,Qt::UserRole).toString().contains(q,Qt::CaseInsensitive));
            }
        });
        connect(stop,&QPushButton::clicked,this,[this]{job.write("\x03",1);status->setText("Stopping...");});
        connect(&job,&QProcess::finished,this,[this](int code,QProcess::ExitStatus s){finish(s==QProcess::NormalExit?code:2);});
        connect(&job,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
            if(e==QProcess::FailedToStart){controls(false);status->setText("Missing archive-engine.exe. Extract the complete package.");}
        });
        controls(false);
    }
};

int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    Studio studio;
    studio.show();
    if(app.arguments().size()==3 && app.arguments()[1]=="--smoke"){
        studio.openArchive(app.arguments()[2]);
        auto timer=new QTimer(&app);
        QObject::connect(timer,&QTimer::timeout,&app,[&]{
            auto tree=studio.findChild<QTreeWidget*>();
            if(tree && tree->topLevelItemCount()==1 && tree->topLevelItem(0)->text(0)=="sample file.txt") app.exit(0);
        });
        timer->start(100);
        QTimer::singleShot(15000,&app,[&]{app.exit(3);});
    } else if(app.arguments().size()==2) studio.openArchive(app.arguments().last());
    return app.exec();
}
