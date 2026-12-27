#include "actors.hpp"
#include "visual.hpp"
#include <rphanim.h>
#include <rpskin.h>
#include <cmath>

namespace actors {
namespace {
using cars::eachAtomic;
using cars::root;
using cars::rw;

// The host checks GTA SA 1.0 US before installing any rendering events.
struct Engine {
    decltype(&RpClumpRender) render = reinterpret_cast<decltype(render)>(0x749B20);
    decltype(&RpHAnimFrameGetHierarchy) frameRig = reinterpret_cast<decltype(frameRig)>(0x7C5160);
    decltype(&RpSkinAtomicGetHAnimHierarchy) atomicRig = reinterpret_cast<decltype(atomicRig)>(0x7C7540);
    decltype(&RpSkinAtomicSetHAnimHierarchy) bind = reinterpret_cast<decltype(bind)>(0x7C7520);
    decltype(&RpSkinGeometryGetSkin) skin = reinterpret_cast<decltype(skin)>(0x7C7550);
    decltype(&RpSkinGetNumBones) boneCount = reinterpret_cast<decltype(boneCount)>(0x7C77E0);
    decltype(&RwMatrixMultiply) multiply = reinterpret_cast<decltype(multiply)>(0x7F18B0);
    decltype(&RwMatrixRotate) rotate = reinterpret_cast<decltype(rotate)>(0x7F1FD0);
    decltype(&RwMatrixTranslate) translate = reinterpret_cast<decltype(translate)>(0x7F2450);
    decltype(&RwMatrixScale) scale = reinterpret_cast<decltype(scale)>(0x7F22C0);
    RpAtomicCallBackRender renderPed = reinterpret_cast<RpAtomicCallBackRender>(0x7335B0);
    int (*alpha)(RpClump*) = reinterpret_cast<decltype(alpha)>(0x732B20);
    void (*setAlpha)(RpClump*, int) = reinterpret_cast<decltype(setAlpha)>(0x732B00);
    const unsigned* frameCounter = reinterpret_cast<const unsigned*>(0xB7CB4C);
};
Engine gta;

template<class T> T& field(void* ped, unsigned offset) {
    return *reinterpret_cast<T*>(static_cast<char*>(ped) + offset);
}
bool valid(RpClump* c) {
    return c && c->object.type == rpCLUMP && root(c);
}
bool valid(RpHAnimHierarchy* rig) {
    return rig && rig->numNodes > 0 && rig->numNodes <= 256 &&
        rig->pNodeInfo && rig->pMatrixArray &&
        !(rig->flags & (rpHANIMHIERARCHYNOMATRICES | rpHANIMHIERARCHYSUBHIERARCHY));
}
int boneIndex(const RpHAnimHierarchy& rig, int id, int hint = -1) {
    if (hint >= 0 && hint < rig.numNodes && rig.pNodeInfo[hint].nodeID == id) return hint;
    for (int i = 0; i < rig.numNodes; ++i) {
        if (rig.pNodeInfo[i].nodeID == id) return i;
    }
    return -1;
}
RpHAnimHierarchy* liveRig(RpClump* clump) {
    RpHAnimHierarchy* result = nullptr;
    eachAtomic(clump, [&](RpAtomic* a) {
        if (!result && a->geometry && gta.skin(a->geometry)) {
            auto* candidate = gta.atomicRig(a);
            if (valid(candidate)) result = candidate;
        }
    });
    return result;
}
void setWorld(RpClump* c, const RwMatrix& matrix) {
    root(c)->modelling = matrix;
    rw.RwFrameUpdateObjectsFn(root(c));
}
RwMatrix worldBone(const RpHAnimHierarchy& rig, int index, const RwMatrix& pedWorld) {
    if (!(rig.flags & rpHANIMHIERARCHYLOCALSPACEMATRICES)) return rig.pMatrixArray[index];
    RwMatrix out;
    gta.multiply(&out, &rig.pMatrixArray[index], &pedWorld);
    return out;
}

struct Asset {
    RpClump* clump{};
    RwTexDictionary* dict{};
    RpHAnimHierarchy* rig{};
    RwFrame* flash{};
    std::vector<std::pair<RpAtomic*, RpAtomicCallBackRender>> atomics;

    ~Asset() {
        if (clump) rw.RpClumpDestroyFn(clump);
        if (dict) rw.RwTexDictionaryDestroyFn(dict);
    }
    bool setup(bool skinned) {
        if (!valid(clump)) return false;
        auto inspect = [&](RwFrame* f) {
            if (skinned && !rig) {
                auto* candidate = gta.frameRig(f);
                if (valid(candidate)) rig = candidate;
            }
            if (!skinned && !flash && cars::node(f) == "gunflash") flash = f;
        };
        cars::eachFrame(root(clump), inspect);
        if (skinned && !rig) return false;
        if (rig) rig->flags &= ~rpHANIMHIERARCHYLOCALSPACEMATRICES;
        bool compatible = true;
        eachAtomic(clump, [&](RpAtomic* a) {
            if (!a->geometry || !cars::frame(a)) { compatible = false; return; }
            auto* skin = gta.skin(a->geometry);
            if (skinned) {
                if (!skin || gta.boneCount(skin) != static_cast<unsigned>(rig->numNodes)) {
                    compatible = false;
                    return;
                }
                gta.bind(a, rig);
                a->renderCallBack = gta.renderPed;
            } else if (skin) {
                compatible = false;
                return;
            } else if (cars::frame(a) == flash) {
                cars::visible(a, false);
            }
            atomics.emplace_back(a, a->renderCallBack);
        });
        return compatible && !atomics.empty();
    }
    void bind(RpHAnimHierarchy* hierarchy) {
        for (const auto& [atomic, callback] : atomics) gta.bind(atomic, hierarchy);
    }
    bool pose(RpHAnimHierarchy& live, const RwMatrix& world, int alpha) {
        bool sameOrder = rig->numNodes == live.numNodes &&
            !(live.flags & rpHANIMHIERARCHYLOCALSPACEMATRICES);
        for (int i = 0; sameOrder && i < rig->numNodes; ++i)
            sameOrder = rig->pNodeInfo[i].nodeID == live.pNodeInfo[i].nodeID;
        // Native skin instancing also distinguishes consecutive peds by their animation hierarchy.
        if (sameOrder) bind(&live);
        else {
            for (int i = 0; i < rig->numNodes; ++i) {
                const int j = boneIndex(live, rig->pNodeInfo[i].nodeID, i);
                if (j < 0) return false;
                rig->pMatrixArray[i] = worldBone(live, j, world);
            }
        }
        setWorld(clump, world);
        gta.setAlpha(clump, alpha);
        return true;
    }
    bool read(cars::Bytes& model, cars::Bytes& textures, bool skinned) {
        if (model.size() > (32u << 20) || textures.size() > (64u << 20)) return false;
        if (!cars::prepare(model, true) || !cars::prepare(textures, false)) return false;
        cars::DictionaryScope restore;
        {
            cars::Stream in(textures);
            if (!in.find(rwID_TEXDICTIONARY)) return false;
            dict = rw.RwTexDictionaryStreamReadFn(in.stream);
        }
        if (!dict) return false;
        rw.RwTexDictionarySetCurrentFn(dict);
        cars::Stream in(model);
        if (!in.find(rwID_CLUMP)) return false;
        clump = rw.RpClumpStreamReadFn(in.stream);
        return setup(skinned);
    }
    void drawAttached(const Attachment& item, const RwMatrix& bone, int alpha) {
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(item.pos[i]) || !std::isfinite(item.rot[i]) ||
                !std::isfinite(item.scale[i])) return;
        const RwV3d axes[] = {{1,0,0}, {0,1,0}, {0,0,1}};
        const RwV3d size = {item.scale[0], item.scale[1], item.scale[2]};
        const RwV3d offset = {item.pos[0], item.pos[1], item.pos[2]};
        RwMatrix local{}, world;
        gta.scale(&local, &size, rwCOMBINEREPLACE);
        for (int i = 0; i < 3; ++i)
            if (item.rot[i] != 0) gta.rotate(&local, &axes[i], item.rot[i], rwCOMBINEPOSTCONCAT);
        gta.translate(&local, &offset, rwCOMBINEPOSTCONCAT);
        gta.multiply(&world, &local, &bone);
        setWorld(clump, world);
        gta.setAlpha(clump, alpha);
        for (auto& [a, original] : atomics) a->renderCallBack = gta.renderPed;
        gta.render(clump);
        for (auto& [a, original] : atomics) a->renderCallBack = original;
    }
};
using Handle = std::shared_ptr<Asset>;
std::map<std::string, Handle> assets;
Handle findAsset(const std::string& key, bool skinned) {
    const auto it = assets.find(key);
    if (it == assets.end() || (it->second->rig != nullptr) != skinned) return {};
    return it->second;
}

struct BodyDraw {
    unsigned depth{};
    void* ped{};
    RpClump* original{};
    Handle visual{};
    void restore() {
        if (visual) {
            auto& slot = field<RpClump*>(ped, 0x18);
            if (slot == visual->clump) slot = original;
            visual->bind(visual->rig);
        }
        ped = nullptr;
        original = nullptr;
        visual.reset();
    }
} body;
struct ObjectDraw {
    unsigned depth{};
    RwObject** slot{};
    RwObject* original{};
    Handle visual{};
} objectDraw;

struct WeaponChoice {
    int id;
    RpClump* original;
    std::weak_ptr<Asset> visual;
};
std::map<void*, WeaponChoice> weapons;
unsigned weaponFrame{};
void updateFrame() {
    if (weaponFrame != *gta.frameCounter) {
        weapons.clear();
        weaponFrame = *gta.frameCounter;
    }
}
// CVisibilityPlugins::ms_weaponPedsForPC is a CLinkList<CPed*> of capacity 100.
struct Link { void* ped; Link* prev; Link* next; };
struct WeaponList { Link head, tail; };
static_assert(sizeof(Link) == 0xc);
WeaponList* weaponList = reinterpret_cast<WeaponList*>(0xC88224);
struct WeaponDraw {
    void* ped{};
    RpClump* original{};
    RwFrame* originalFlash{};
    RwFrame* installedFlash{};
    Handle visual{};
    RpMaterial* flashMaterial{};
    RwTexture* savedTexture{};
    RwTexture* borrowedTexture{};
};
bool useNativeFlash{};
RpMaterial* flashSurface(RpClump* model, RwFrame* flash) {
    RpMaterial* surface = nullptr;
    if (valid(model) && flash) eachAtomic(model, [&](RpAtomic* atomic) {
        if (surface || !atomic->geometry || cars::frame(atomic)!=flash) return;
        auto& list=atomic->geometry->matList;
        if (list.numMaterials>0 && list.materials) surface=list.materials[0];
    });
    return surface;
}
std::array<WeaponDraw, 100> activeWeapons;
size_t activeCount{};
unsigned passDepth{};
}

int weaponId(void* ped) {
    if (!ped) return -1;
    const auto slot = field<unsigned char>(ped, 0x718);
    return slot < 13 ? field<int>(ped, 0x5A0 + 0x1C * slot) : -1;
}
bool load(const std::string& key, const std::filesystem::path& dff,
          const std::filesystem::path& txd, bool skinned) {
    auto model = cars::read(dff, 32), textures = cars::read(txd, 64);
    return loadMemory(key, model, textures, skinned);
}
bool loadMemory(const std::string& key, cars::Bytes& dff, cars::Bytes& txd, bool skinned) {
    if (key.empty()) return false;
    auto incoming = std::make_shared<Asset>();
    if (!incoming->read(dff, txd, skinned)) return false;
    assets.insert_or_assign(key, std::move(incoming));
    return true;
}
RpClump* preview(const std::string& key) {
    auto it = assets.find(key);
    return it == assets.end() ? nullptr : it->second->clump;
}
void release(const std::string& key) { assets.erase(key); }

void before(void* ped, const std::string& skinKey, const std::string& weaponKey,
            const std::vector<Attachment>& accessories) {
    if (body.depth++ || !ped) return;
    if (!weaponKey.empty() || !weapons.empty()) {
        updateFrame();
        auto weapon = findAsset(weaponKey, false);
        auto* model = field<RpClump*>(ped, 0x4F4);
        if (weapon && valid(model)) weapons.insert_or_assign(ped, WeaponChoice{weaponId(ped), model, weapon});
        else weapons.erase(ped);
    }
    if (skinKey.empty() && accessories.empty()) return;
    auto& current = field<RpClump*>(ped, 0x18);
    if (!valid(current)) return;
    auto* live = liveRig(current);
    if (!live) return;
    const auto& world = *rw.RwFrameGetLTMFn(root(current));
    const auto alpha = gta.alpha(current);
    auto skin = findAsset(skinKey, true);
    for (const auto& item : accessories) {
        auto object = findAsset(item.key, false);
        if (!object) continue;
        const int j = boneIndex(*live, item.bone);
        if (j >= 0 && alpha > 0) object->drawAttached(item, worldBone(*live, j, world), alpha);
    }
    if (skin && skin->pose(*live, world, alpha)) {
        body.ped = ped;
        body.original = current;
        body.visual = std::move(skin);
        current = body.visual->clump;
    }
}
void after(void*) {
    if (body.depth && !--body.depth) body.restore();
}
void useGameFlash(bool enabled) { useNativeFlash=enabled; }
int attachedId(unsigned model) {
    if(model>=321 && model<=326)return int(model)-311;
    if(model==331)return 1;
    if(model>=333 && model<=339)return int(model)-331;
    if(model==341)return 9;
    if(model>=342 && model<=344)return int(model)-326;
    if(model==355 || model==356)return int(model)-325;
    if(model==372)return 32;
    if((model>=346 && model<=353)||(model>=357 && model<=369))return int(model)-324;
    return model==371 ? 46 : -1;
}
void beforeObject(void* entity,const std::string& key) {
    auto& s=objectDraw;
    if(s.depth++ || !entity || key.empty())return;
    auto visual=findAsset(key,false);
    if(!visual || !valid(visual->clump))return;
    auto& current=field<RwObject*>(entity,0x18);
    if(!current || (current->type!=rpATOMIC && current->type!=rpCLUMP) || !current->parent)return;
    auto* matrix=rw.RwFrameGetLTMFn(static_cast<RwFrame*>(current->parent));
    if(!matrix)return;
    for(auto v:{matrix->right,matrix->up,matrix->at,matrix->pos})
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return;
    setWorld(visual->clump,*matrix);
    s.slot=&current;s.original=current;s.visual=std::move(visual);
    current=&s.visual->clump->object;
}
void afterObject() {
    auto& s=objectDraw;
    if(!s.depth || --s.depth)return;
    if(s.slot && *s.slot==&s.visual->clump->object)*s.slot=s.original;
    s={};
}
void beforeWeapons() {
    if (passDepth++ || weapons.empty()) return;
    updateFrame();
    if (weapons.empty()) return;
    auto* link = weaponList->tail.prev;
    for (size_t i = 0; link && link != &weaponList->head && i < activeWeapons.size(); ++i, link = link->prev) {
        auto it = weapons.find(link->ped);
        if (it == weapons.end()) continue;
        auto& native = field<RpClump*>(link->ped, 0x4F4);
        auto& flash = field<RwFrame*>(link->ped, 0x4F8);
        auto visual = it->second.visual.lock();
        if (!visual || it->second.original != native || it->second.id != weaponId(link->ped)) continue;
        auto* installed = flash ? visual->flash : nullptr;
        auto& draw = activeWeapons[activeCount++];
        draw = {link->ped, native, flash, installed, std::move(visual)};
        if (useNativeFlash && installed) {
            auto* effect=flashSurface(native,flash);
            auto* custom=flashSurface(draw.visual->clump,installed);
            if (custom && effect && effect->texture && effect->texture!=custom->texture) {
                draw.flashMaterial=custom;
                draw.savedTexture=custom->texture;
                draw.borrowedTexture=effect->texture;
                custom->texture=effect->texture;
            }
        }
        native = draw.visual->clump;
        flash = installed;
    }
}
void afterWeapons() {
    if (!passDepth || --passDepth) return;
    while (activeCount) {
        auto& draw = activeWeapons[--activeCount];
        if (draw.flashMaterial && draw.flashMaterial->texture==draw.borrowedTexture)
            draw.flashMaterial->texture=draw.savedTexture;
        auto& slot = field<RpClump*>(draw.ped, 0x4F4);
        auto& flash = field<RwFrame*>(draw.ped, 0x4F8);
        const bool ours = slot == draw.visual->clump;
        if (ours) slot = draw.original;
        if (flash == draw.installedFlash && (ours || flash)) {
            flash = slot == draw.original ? draw.originalFlash : nullptr;
        }
        draw = {};
    }
}
void shutdown() {
    if(objectDraw.depth){objectDraw.depth=1;afterObject();}
    if (passDepth) { passDepth = 1; afterWeapons(); }
    body.restore();
    body.depth = 0;
    weapons.clear();
    assets.clear();
}
}
