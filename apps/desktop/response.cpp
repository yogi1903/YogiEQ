#include "studio.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
struct Point {double hz,db;};
std::vector<Point> curvePoints(QVariantList values){
    std::vector<Point> out;out.reserve(values.size());
    for(const auto& v:values){auto p=v.toMap();double x=p.value("frequency").toDouble();if(x>0)out.push_back({x,p.value("db").toDouble()});}
    return out;
}
double interpolate(const std::vector<Point>& p,double hz) {
    auto right=std::lower_bound(p.begin(),p.end(),hz,[](const Point& a,double x){return a.hz<x;});
    if(right==p.begin())return p.front().db;
    if(right==p.end())return p.back().db;
    auto left=right-1;double t=std::log(hz/left->hz)/std::log(right->hz/left->hz);
    return left->db+(right->db-left->db)*t;
}
}
QVariantList Studio::response(int n,int lane) const {
    if(n<2||n>4096||lane<0||lane>9)return {};
    int cacheKey=(n<<4)+lane;if(responseCache.contains(cacheKey))return responseCache.value(cacheKey);
    const auto rate=std::max(1,telemetry.value("inputRate",48000).toInt());const auto sampleRate=rate<8000?48000:rate;
    std::vector<double> frequencies(n);
    for(int i=0;i<n;++i)frequencies[i]=20.*std::pow(1000.,double(i)/(n-1));
    auto source=doc.value("compareHeld").toBool()?reference:doc;
    const auto measurement=doc.value("measurement").toMap();
    auto desired=target();std::vector<Point> points;
    if(lane==2||lane==3||lane==8)points=curvePoints(measurement.value("points").toList());
    if(lane==4||lane==5){
        if(measurement.isEmpty())return {};
        for(const auto& t:targets){auto m=t.toMap();if(m.contains("lower")){points=curvePoints(m.value(lane==4?"lower":"upper").toList());break;}}
    }
    if(lane==6){if(doc.value("target")=="None")return {};points=curvePoints(desired.value("points").toList());}
    if(lane>=2 && lane<=6 && points.empty())return {};
    if(lane==9){
        auto bands=doc.value("bands").toList();auto idx=doc.value("selected",-1).toInt();
        if(idx<0 || idx>=bands.size())return {};
        source={{"bands",QVariantList{bands[idx]}}};
    }
    if(lane==8){if(autoPreview.isEmpty())return {};
        source.clear();
        if(autoPreview.contains("bands"))source["bands"]=autoPreview["bands"];
        if(autoPreview.contains("irPath")){source["convolution"]=true;source["irPath"]=autoPreview["irPath"];}}
    std::vector<double> response(n,0);
    if(lane==0||lane==1||lane==3||lane==7||lane==8||lane==9){
        auto cfg=studio::dspSettings(source);
        auto ir=source.value("irPath").toString();
        if((cfg.convolutionEnabled||lane==7) && !ir.isEmpty()){
            QString key=ir+QString::number(sampleRate)+QString::number(source.value("irExtend").toBool());
            if(cachedIrKey!=key){cachedIr.reset();try{cachedIr=studio::impulseAt(ir,sampleRate,source.value("irExtend").toBool());}
                catch(const std::exception&){ }cachedIrKey=key;}cfg.impulse=cachedIr;
        }
        if(lane==7){if(!cfg.impulse)return {};response=eq::impulseResponseGridDb(*cfg.impulse,frequencies);}
        else if(lane>=8||!doc.value("bypass").toBool()){
            auto side=lane==1 || (lane==9 && cfg.bands.front().channel==eq::Channel::Right)?eq::Channel::Right:eq::Channel::Left;
            if(lane==3){
                const auto edit=doc.value("editChannel").toString();
                side=edit=="Left"?eq::Channel::Left:edit=="Right"?eq::Channel::Right:eq::Channel::Both;
            }
            response=eq::responseGridDb(cfg,sampleRate,frequencies,side);
        }
    }
    QVariantList out;out.reserve(n);
    for(int i=0;i<n;++i){double db=response[i];if(!points.empty())db+=interpolate(points,frequencies[i]);
        if(lane==2||lane==3||lane==8)db+=doc.value("curveOffset").toDouble();
        out.append(std::isfinite(db)?db:-140.);}
    responseCache.insert(cacheKey,out);return out;
}

