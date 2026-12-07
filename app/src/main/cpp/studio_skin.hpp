#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <vector>
#include "studio_mesh.hpp"
#include "studio_rig.hpp"

namespace studio::skin {
inline float distToSegment(float px,float py,const rig::World& w){
    const float vx=w.x1-w.x0,vy=w.y1-w.y0,l2=vx*vx+vy*vy;
    float t=l2>0.f?((px-w.x0)*vx+(py-w.y0)*vy)/l2:0.f;
    t=std::max(0.f,std::min(1.f,t));
    return std::hypot(px-(w.x0+vx*t),py-(w.y0+vy*t));
}
struct Segment{size_t boneIndex=0;rig::World rest,current;};

inline bool pose(const std::vector<mesh::P>& rest,const std::vector<rig::World>& restPose,
                 const std::vector<rig::World>& currentPose,const std::vector<rig::Bone>& bones,
                 const std::vector<rig::WeightStamp>& stamps,std::vector<mesh::P>& out){
    if(restPose.empty()||currentPose.empty()||bones.empty())return false;
    std::map<int,const rig::World*> restById,currentById;
    for(const auto& w:restPose)restById[w.id]=&w;
    for(const auto& w:currentPose)currentById[w.id]=&w;
    std::vector<Segment> segs;std::vector<std::vector<size_t>> byBone(bones.size());
    for(size_t bi=0;bi<bones.size();++bi){
        if(!restById.count(bones[bi].id)||!currentById.count(bones[bi].id))continue;
        const auto rp=rig::curvePointsForBone(bones[bi],restPose,bones);
        const auto cp=rig::curvePointsForBone(bones[bi],currentPose,bones);
        if(rp.size()<2||rp.size()!=cp.size())continue;
        for(size_t j=1;j<rp.size();++j){
            rig::World a{},b{};a.id=b.id=bones[bi].id;
            a.x0=rp[j-1].first;a.y0=rp[j-1].second;a.x1=rp[j].first;a.y1=rp[j].second;
            b.x0=cp[j-1].first;b.y0=cp[j-1].second;b.x1=cp[j].first;b.y1=cp[j].second;
            a.rot=std::atan2(a.y1-a.y0,a.x1-a.x0);b.rot=std::atan2(b.y1-b.y0,b.x1-b.x0);
            byBone[bi].push_back(segs.size());segs.push_back({bi,a,b});
        }
    }
    if(segs.empty())return false;
    std::map<int,size_t> indexById;for(size_t i=0;i<bones.size();++i)indexById[bones[i].id]=i;
    out.resize(rest.size());
    std::vector<float> weights(segs.size(),0.f),painted(bones.size(),0.f);
    for(size_t pi=0;pi<rest.size();++pi){
        const auto p=rest[pi];
        std::fill(weights.begin(),weights.end(),0.f);
        std::fill(painted.begin(),painted.end(),0.f);
        for(const auto& stamp:stamps){
            auto it=indexById.find(stamp.bone);if(it==indexById.end())continue;
            const float d=std::hypot(p.x-stamp.x,p.y-stamp.y);if(d>=stamp.radius||stamp.value==0.f)continue;
            const float q=1.f-d/stamp.radius;
            painted[it->second]=std::max(-1.f,std::min(1.f,painted[it->second]+stamp.value*q*q));
        }
        float total=0.f;
        for(size_t bi=0;bi<bones.size();++bi){
            const auto& ids=byBone[bi];if(ids.empty())continue;
            float nearest=std::numeric_limits<float>::max(),rawSum=0.f;
            for(size_t j=0;j<ids.size();++j){
                const float d=distToSegment(p.x,p.y,segs[ids[j]].rest);
                nearest=std::min(nearest,d);rawSum+=1.f/(d*d+16.f);
            }
            if(rawSum<1e-8f)continue;
            // Influência limitada à vizinhança do osso. Sem raio explícito, usa-se
            // um alcance automático proporcional ao comprimento, limitado para não
            // puxar partes distantes do personagem para o esqueleto.
            const float automaticRadius=std::max(24.f,std::min(140.f,bones[bi].len*0.72f));
            const float radius=bones[bi].influenceRadius>0.f?bones[bi].influenceRadius:automaticRadius;
            if(nearest>=radius && painted[bi]<=0.f)continue;
            const float q=std::max(0.f,std::min(1.f,1.f-nearest/radius));
            float bw=q*q*(3.f-2.f*q); // smoothstep: transição contínua até peso zero.
            if(painted[bi]>0.f)bw=std::max(bw,painted[bi]);
            else if(painted[bi]<0.f)bw*=1.f+painted[bi];
            for(size_t j=0;j<ids.size();++j){
                const float d=distToSegment(p.x,p.y,segs[ids[j]].rest);
                const float raw=1.f/(d*d+16.f);
                weights[ids[j]]=bw*raw/rawSum;total+=weights[ids[j]];
            }
        }
        if(total<1e-8f){out[pi]=p;continue;}
        // Soma abaixo de 1 conserva uma parcela neutra (posição original). Assim,
        // pontos longe dos ossos não são arrastados só porque existe um esqueleto.
        // Acima de 1, os pesos de ossos são normalizados entre si.
        const float boneScale=1.f/std::max(1.f,total);
        const float neutralWeight=std::max(0.f,1.f-total);
        float x=neutralWeight*p.x,y=neutralWeight*p.y;
        for(size_t si=0;si<segs.size();++si){
            const float weight=weights[si]*boneScale;if(weight<=0.f)continue;
            const auto& seg=segs[si];
            const float angle=std::remainder(seg.current.rot-seg.rest.rot,6.2831853071795864769f);
            const float cs=std::cos(angle),sn=std::sin(angle),dx=p.x-seg.rest.x0,dy=p.y-seg.rest.y0;
            x+=weight*(seg.current.x0+dx*cs-dy*sn);y+=weight*(seg.current.y0+dx*sn+dy*cs);
        }
        out[pi]={x,y};
    }
    return true;
}

// Compatibilidade com a API antiga: sem metadados, todos os segmentos são retos.
inline bool pose(const std::vector<mesh::P>& rest,const std::vector<rig::World>& rp,
                 const std::vector<rig::World>& cp,std::vector<mesh::P>& out){
    std::vector<rig::Bone> bones;bones.reserve(rp.size());
    for(const auto& w:rp){rig::Bone b;b.id=w.id;b.len=std::hypot(w.x1-w.x0,w.y1-w.y0);bones.push_back(b);}
    return pose(rest,rp,cp,bones,{},out);
}
} // namespace studio::skin
