#include "mapviewport.h"
#include <QGuiApplication>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>
#include <QtMath>
#include <cmath>
#include <cstdio>

static double lift() {
    constexpr double a[]={.181722,.488695,.181645,.488700}, h[]={.775244,.826024,.781057,.831875}, k[]={-2.723,-2.722996,-2.722997,-2.722993};
    constexpr double hy[]={-.097399,.097412,-.0974,.097412}, wy[]={-.0425,.0425,-.0425,.0425};
    double lowest=1e9;
    for(int i=0;i<4;++i) {
        double z=std::sin(a[i])*(hy[i]+wy[i])+std::cos(a[i])*(-.2*std::cos(h[i])-.218999*std::cos(h[i]+k[i]));
        lowest=std::min(lowest,z-.07993);
    }
    return -lowest;
}
int main(int argc,char **argv) {
    bool software=qEnvironmentVariableIntValue("PAW_SOFTWARE");
    QQuickWindow::setGraphicsApi(software ? QSGRendererInterface::Software : QSGRendererInterface::OpenGL);
    QGuiApplication app(argc,argv);
    QQuickWindow window; window.setColor(Qt::black);
    int w=qEnvironmentVariableIntValue("PAW_W"); if(!w) w=320;
    int h=qEnvironmentVariableIntValue("PAW_H"); if(!h) h=320;
    window.resize(w,h);
    auto *map=new MapViewport(window.contentItem()); map->setSize(QSizeF(w,h));
    map->setPointStride(3); map->setMapPoints({-1,-1,0,1,1,0});
    bool depth=qEnvironmentVariableIntValue("PAW_DEPTH");
    if(!depth) {
        map->setViewYaw(qEnvironmentVariable("PAW_YAW", "34").toDouble());
        map->setViewPitch(qEnvironmentVariable("PAW_PITCH", "55").toDouble());
        map->setPanX(qEnvironmentVariable("PAW_PANX", "21").toDouble());
        map->setPanY(qEnvironmentVariable("PAW_PANY", "-17").toDouble());
        map->setZoom(qEnvironmentVariable("PAW_ZOOM", "1.1").toDouble());
    }
    window.show();
    if(qEnvironmentVariableIntValue("PAW_LIFECYCLE")) {
        window.setPersistentSceneGraph(false);
        QTimer::singleShot(250,[&]{window.hide(); window.releaseResources();});
        QTimer::singleShot(500,[&]{window.resize(480,240); map->setSize(QSizeF(480,240));window.show();});
        QTimer::singleShot(750,[&]{window.hide();window.releaseResources();});
        QTimer::singleShot(1000,[&]{window.show();});
    }
    QTimer::singleShot(2400,[&] {
        printf("gpu enabled=%d\n", int(map->m_gpuRobotEnabled)); auto image=window.grabWindow();
        if(image.isNull()){ qCritical("empty image"); app.exit(2); return;}
        if (!qEnvironmentVariableIsEmpty("PAW_IMAGE")) image.save(qEnvironmentVariable("PAW_IMAGE"));
        auto actual=window.rendererInterface()->graphicsApi();
        if ((!software && actual!=QSGRendererInterface::OpenGL) || (software && actual!=QSGRendererInterface::Software)) { qCritical("wrong graphics API"); app.exit(3); return; }
        if (bool(map->m_gpuRobotEnabled) != (!software && !qEnvironmentVariableIntValue("PAW_SHADER_FAIL"))) {qCritical("wrong renderer selected");app.exit(7);return;}
        const double dpr=image.devicePixelRatio();
        auto sample=[&](QVector3D point) {auto p=map->projectPoint(point);return image.pixelColor(qRound(p.x()*image.width()/window.width()),qRound(p.y()*image.height()/window.height()));};
        if(depth){
            auto l=sample(QVector3D(-.30,-.30,lift())); auto r=sample(QVector3D(.30,-.30,lift()));
            printf("depth left rgb=%d,%d,%d right rgb=%d,%d,%d\n",l.red(),l.green(),l.blue(),r.red(),r.green(),r.blue());
            app.exit(l.green()>l.red()*2 && r.red()>r.green()*2 ? 0:4);
        } else {
            auto p=map->projectPoint(QVector3D(.22,-.053333,lift())); auto c=sample(QVector3D(.22,-.053333,lift()));
            auto p0=map->projectPoint(QVector3D(.22,-.053333,0)); auto world=map->worldAt(p0.x(),p0.y());
            if (std::abs(world.x()-.22)>0.0001 || std::abs(world.y()+.053333)>0.0001) {qCritical("worldAt mismatch");app.exit(6);return;}
            printf("projection expected x=%.2f y=%.2f rgb=%d,%d,%d lift=%.4f dpr=%.2f\n",p.x(),p.y(),c.red(),c.green(),c.blue(),lift(),dpr);
            app.exit(c.red()>80 && c.red()>c.green()*2 ? 0:5);
        }
    });
    return app.exec();
}
