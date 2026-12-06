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
    std::vector<float> cs(nb),sn(nb);
    for(size_t b=0;b<nb;++b){const float a=cur[b].rot-restPose[b].rot;cs[b]=std::cos(a);sn[b]=std::sin(a);}
    out.resize(rest.size());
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
        float paintedTotal=0.f;
        std::vector<float> painted(nb,0.f);
        for(const auto& stamp:stamps){
            const float dx=p.x-stamp.x,dy=p.y-stamp.y,d=std::hypot(dx,dy);
            if(d>=stamp.radius || stamp.value<=0.f) continue;
            auto it=std::find_if(restPose.begin(),restPose.end(),[&](const rig::World& w){return w.id==stamp.bone;});
            if(it==restPose.end()) continue;
            const size_t bi=static_cast<size_t>(it-restPose.begin());
            const float q=1.f-d/stamp.radius;
            painted[bi]=std::max(painted[bi],stamp.value*q*q);
        }
        for(float w:painted) paintedTotal+=w;
        if(paintedTotal>0.0001f){
            for(size_t b=0;b<nb;++b) weights[b]=std::max(weights[b],painted[b]*4.f);
        }
        for(float w:weights) total+=w;
        if(total<1e-8f){weights.assign(nb,0.f);weights[0]=1.f;total=1.f;}
        float x=0.f,y=0.f;
        for(size_t b=0;b<nb;++b){
            const float w=weights[b]/total;
            if(w<=0.f)continue;
            const float dx=p.x-restPose[b].x0,dy=p.y-restPose[b].y0;
            x+=w*(cur[b].x0+dx*cs[b]-dy*sn[b]);
            y+=w*(cur[b].y0+dx*sn[b]+dy*cs[b]);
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
