// Skinning: move os pontos de uma malha (studio_mesh.hpp) de acordo com a pose dos ossos (studio_rig.hpp).
// Cada ponto segue os 2 ossos mais próximos em repouso, com peso inverso ao quadrado da distância ao osso (linear blend skinning).
// Assim "Pose" deforma o desenho a sério: rodar o braço leva a malha do braço atrás.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "studio_mesh.hpp"
#include "studio_rig.hpp"

namespace studio::skin {

inline float distToSegment(float px, float py, const rig::World& w) {
    const float vx = w.x1 - w.x0, vy = w.y1 - w.y0, l2 = vx * vx + vy * vy;
    float t = l2 > 0.f ? ((px - w.x0) * vx + (py - w.y0) * vy) / l2 : 0.f;
    t = std::max(0.f, std::min(1.f, t));
    return std::hypot(px - (w.x0 + vx * t), py - (w.y0 + vy * t));
}

/** Skinning com influência automática suave e pintura manual aditiva por pincel.
 * As marcas pintadas substituem gradualmente o peso automático na zona do pincel.
 */
inline bool pose(const std::vector<mesh::P>& rest, const std::vector<rig::World>& restPose,
                 const std::vector<rig::World>& cur, const std::vector<rig::Bone>& bones,
                 const std::vector<rig::WeightStamp>& stamps, std::vector<mesh::P>& out) {
    const size_t nb=std::min(restPose.size(),cur.size());
    if (!nb) return false;
    std::map<int,const rig::Bone*> boneById;
    for (const auto& b:bones) boneById[b.id]=&b;
    // Por osso: base de repouso (cr,sr), base atual (cc,sc) e escala do comprimento (stretch); com escala 1 é só uma rotação.
    std::vector<float> cr(nb),sr(nb),cc(nb),sc(nb),st(nb);
    for(size_t b=0;b<nb;++b){
        cr[b]=std::cos(restPose[b].rot);sr[b]=std::sin(restPose[b].rot);cc[b]=std::cos(cur[b].rot);sc[b]=std::sin(cur[b].rot);
        const float lr=std::hypot(restPose[b].x1-restPose[b].x0,restPose[b].y1-restPose[b].y0),lc=std::hypot(cur[b].x1-cur[b].x0,cur[b].y1-cur[b].y0);
        st[b]=lr>1e-4f?std::max(0.05f,std::min(20.f,lc/lr)):1.f;
    }
    out.resize(rest.size());
    // Osso de cada marca de peso, resolvido uma vez (antes era procurado para cada ponto).
    std::vector<int> stampBone(stamps.size(),-1);
    for(size_t si=0;si<stamps.size();++si){
        for(size_t b=0;b<nb;++b) if(restPose[b].id==stamps[si].bone){stampBone[si]=static_cast<int>(b);break;}
    }
    for(size_t i=0;i<rest.size();++i){
        const auto p=rest[i];
        std::vector<float> weights(nb,0.f);
        float total=0.f;
        for(size_t b=0;b<nb;++b){
            const auto bi=boneById.find(restPose[b].id);
            const float d=distToSegment(p.x,p.y,restPose[b]);
            const float radius=(bi!=boneById.end() && bi->second->influenceRadius>0.f)?bi->second->influenceRadius:0.f;
            float w=1.f/(d*d+16.f);
            if(radius>0.f){const float q=std::max(0.f,1.f-d/radius);w*=q*q;}
            weights[b]=w;
        }
        // Peso pintado: gaussiano suave, independente por osso. A influência é misturada com o automático.
        std::vector<float> painted(nb,0.f);
        for(size_t si=0;si<stamps.size();++si){
            const auto& stamp=stamps[si];
            const int bi0=stampBone[si];
            if(bi0<0 || stamp.value==0.f) continue;
            const float dx=p.x-stamp.x,dy=p.y-stamp.y;
            if(std::fabs(dx)>=stamp.radius || std::fabs(dy)>=stamp.radius) continue;
            const float d=std::hypot(dx,dy);
            if(d>=stamp.radius) continue;
            const size_t bi=static_cast<size_t>(bi0);
            const float q=1.f-d/stamp.radius;
            painted[bi]=std::max(-1.f,std::min(1.f,painted[bi]+stamp.value*q*q));
        }
        for(size_t b=0;b<nb;++b) {
            if(painted[b]>0.f) weights[b]=std::max(weights[b],painted[b]*4.f);
            else if(painted[b]<0.f) weights[b]*=(1.f+painted[b]);
        }
        for(float w:weights) total+=w;
        if(total<1e-8f){out[i]=p;continue;}
        float x=0.f,y=0.f;
        for(size_t b=0;b<nb;++b){
            const float w=weights[b]/total;
            if(w<=0.f)continue;
            const float dx=p.x-restPose[b].x0,dy=p.y-restPose[b].y0;
            const float u=(dx*cr[b]+dy*sr[b])*st[b],v=-dx*sr[b]+dy*cr[b];
            x+=w*(cur[b].x0+u*cc[b]-v*sc[b]);
            y+=w*(cur[b].y0+u*sc[b]+v*cc[b]);
        }
        out[i]={x,y};
    }
    return true;
}
inline bool pose(const std::vector<mesh::P>& rest,const std::vector<rig::World>& rp,
                 const std::vector<rig::World>& cp,std::vector<mesh::P>& out){
    return pose(rest,rp,cp,std::vector<rig::Bone>{},std::vector<rig::WeightStamp>{},out);
}
}  // namespace studio::skin
