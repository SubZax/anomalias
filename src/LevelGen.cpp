#include "LevelGen.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <tuple>
#include <unordered_set>

namespace anomalias {

    namespace {
        constexpr float GRID = 30.f;
        constexpr float ZONE_WIDTH = 300.f;
        constexpr float ZONE_GAP = 450.f;      // separación mínima entre zonas
        constexpr float START_MARGIN = 700.f;  // nada de anomalías justo al empezar
        constexpr float END_MARGIN = 900.f;
        constexpr float REACH_Y = 100.f;       // alcance vertical de los cambios
        constexpr float VIEW_X = 45.f;         // margen extra de la miniatura
        constexpr float VIEW_Y = 150.f;
        constexpr int MAX_GROUP = 9999;

        std::unordered_set<int> const HAZARDS = {
            8, 39, 103, 392, 144, 145, 177, 178, 179, 205, 216, 217, 218, 458, 459,
            88, 89, 98, 183, 184, 185, 186, 187, 188, 397, 398, 399,
            675, 676, 677, 678, 679, 680, 740, 741, 742,
            1619, 1620, 1701, 1702, 1703, 1705, 1706, 1707, 1708, 1709, 1710,
            1734, 1735, 1736
        };
        // Pinchos de suelo: matan, pero cambiarlos apenas se nota.
        std::unordered_set<int> const GROUND_SPIKES = {
            9, 61, 135, 243, 244, 363, 364, 365, 366, 367, 368, 421, 422, 446, 447,
            667, 720, 768, 989, 991
        };
        std::unordered_set<int> const SOLIDS = {
            1, 2, 3, 4, 6, 7, 40, 62, 65, 66, 68, 69, 70, 71, 72, 74, 75, 76, 77, 78,
            81, 82, 83, 90, 91, 92, 93, 94, 95, 96, 116, 117, 118, 119, 121, 122, 146, 147,
            160, 161, 162, 163, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176,
            192, 194, 195, 196, 197, 204, 206, 207, 208, 209, 210, 212, 213, 215, 219, 220,
            247, 248, 249, 250, 251, 252, 253, 254, 255, 256, 257, 258, 260, 261, 263, 264,
            265, 267, 268, 269, 270, 271, 272, 274, 275, 467, 468, 469, 470, 471, 472, 473,
            474, 475, 661, 662, 663, 664, 1561, 1562, 1563, 1564
        };
        std::vector<int> const ORBS = { 36, 84, 141, 1022, 1330, 1333, 1704, 1751, 3004 };
        std::vector<int> const PADS = { 35, 67, 140, 1332, 3005 };
        std::vector<int> const MODE_PORTALS = { 12, 13, 47, 111, 660, 745, 1331, 1933 };
        std::vector<int> const GRAVITY_PORTALS = { 10, 11 };
        std::vector<int> const SPEED_PORTALS = { 200, 201, 202, 203, 1334 };
        std::vector<int> const SIZE_PORTALS = { 99, 101 };
        std::unordered_set<int> const OTHER_PORTALS = { 45, 46, 286, 287, 747, 749, 2064, 2902, 2926 };
        std::unordered_set<int> const TRIGGERS = {
            22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 55, 56, 57, 58, 59, 104, 105,
            221, 717, 718, 743, 744, 899, 900, 901, 914, 915, 1006, 1007, 1049, 1268, 1346,
            1347, 1520, 1585, 1595, 1611, 1612, 1613, 1615, 1616, 1811, 1812, 1814, 1815,
            1816, 1817, 1818, 1819, 1912, 1913, 1914, 1915, 1916, 1917, 1931, 1932, 1934,
            1935, 2015, 2016, 2062, 2063, 2066, 2067, 2068, 2899, 2900, 2901, 2903, 2904,
            2905, 2907, 2909, 2910, 2911, 2912, 2913, 2914, 2915, 2916, 2917, 2919, 2920,
            2921, 2922, 2923, 2924, 2925, 2999, 3006, 3007, 3008, 3009, 3010, 3011, 3012,
            3013, 3014, 3015, 3016, 3017, 3018, 3019, 3020, 3021, 3022, 3023, 3024, 3029,
            3030, 3031, 3032, 3033, 3600, 3602, 3603, 3604, 3605, 3606, 3607, 3608, 3609,
            3612, 3613, 3614, 3615, 3617, 3618, 3619, 3620, 3640, 3641, 3642, 3643, 3645,
            3655, 3660, 3661, 3662
        };

        bool has(std::vector<int> const& list, int id) {
            return std::find(list.begin(), list.end(), id) != list.end();
        }

        // Familia de objetos intercambiables entre sí.
        std::vector<int> const* familyOf(int id) {
            for (auto* list : { &ORBS, &PADS, &MODE_PORTALS, &GRAVITY_PORTALS, &SPEED_PORTALS, &SIZE_PORTALS }) {
                if (has(*list, id)) return list;
            }
            return nullptr;
        }

        float toFloat(std::string_view s, float fallback = 0.f) {
            if (!s.empty() && s.front() == '+') s.remove_prefix(1);
            std::string copy(s);
            char* end = nullptr;
            float value = std::strtof(copy.c_str(), &end);
            return end == copy.c_str() || !std::isfinite(value) ? fallback : value;
        }

        std::string number(float v) {
            if (std::fabs(v - std::round(v)) < 0.001f) return std::to_string(static_cast<int>(std::lround(v)));
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.3f", v);
            return buf;
        }

        template <class T>
        T const& pick(std::vector<T> const& list, std::mt19937& rng) {
            return list[std::uniform_int_distribution<size_t>(0, list.size() - 1)(rng)];
        }

        bool chance(double p, std::mt19937& rng) { return std::bernoulli_distribution(p)(rng); }

        bool isAnchor(Kind k) {
            return k == Kind::Hazard || k == Kind::Orb || k == Kind::Pad || k == Kind::Portal;
        }
        bool isGameplay(Kind k) { return isAnchor(k) || k == Kind::Solid || k == Kind::Spikes; }

        // Objetos superpuestos (el pincho y su decoración) que se tratan como una sola pieza.
        struct Unit {
            std::vector<int> objs;  // índices; el primero manda
            Kind kind;
            float x, y;
        };

        // Copia de trabajo de una zona a la que se aplican los cambios.
        struct Draft {
            struct Piece {
                Obj obj;
                int source;      // índice original, o -1 si es nuevo
                bool changed = false;
            };
            std::vector<Piece> pieces;
            std::set<int> touched;           // originales modificados o borrados
            std::vector<float> changedAt;    // X de cada cambio
        };

        PreviewObj previewOf(Obj const& o) {
            auto flag = [&](int key) { auto* v = o.get(key); return v && *v == "1"; };
            float scale = 1.f, sx = 1.f, sy = 1.f;
            if (auto* v = o.get(32)) scale = toFloat(*v, 1.f);
            sx = sy = scale;
            if (auto* v = o.get(128)) sx = toFloat(*v, scale);
            if (auto* v = o.get(129)) sy = toFloat(*v, scale);
            return { o.id, o.x, o.y, o.rot, sx, sy, flag(4), flag(5), kindOf(o.id) };
        }

        class ZoneBuilder {
        public:
            ZoneBuilder(std::vector<Obj> const& objs, std::vector<int> nearby, float x0, float focusY, std::mt19937& rng)
                : m_objs(objs), m_nearby(std::move(nearby)), m_x0(x0), m_focusY(focusY), m_rng(rng) {
                this->findUnits();
            }

            size_t unitCount() const { return m_units.size(); }

            // Aplica `changes` cambios al azar. Devuelve nada si no consigue ninguno.
            std::optional<Draft> makeFake(int changes) {
                Draft d = this->freshDraft();
                int done = 0;
                for (int tries = 0; tries < 40 && done < changes; tries++) {
                    if (this->randomChange(d)) done++;
                }
                if (done == 0) return std::nullopt;
                return d;
            }

            // La zona "rota": un muro de pinchos que no se puede pasar.
            Draft makeCorrupted() {
                Draft d = this->freshDraft();
                // Sin orbes ni pads que puedan ayudar.
                for (auto const& u : m_units) {
                    if (u.kind == Kind::Orb || u.kind == Kind::Pad) this->eraseUnit(d, u);
                }
                float mid = m_x0 + ZONE_WIDTH / 2.f;
                mid = std::floor(mid / GRID) * GRID + GRID / 2.f;
                float low = std::max(15.f, std::floor((m_focusY - 180.f) / GRID) * GRID + 15.f);
                for (int row = 0; row < 14; row++) {
                    for (int col = 0; col < 2; col++) {
                        Obj spike;
                        spike.set(1, "8");
                        spike.id = 8;
                        spike.setPos(mid + col * GRID, low + row * GRID);
                        if (col == 1) { spike.set(6, "180"); spike.rot = 180.f; }
                        d.pieces.push_back({ std::move(spike), -1, true });
                    }
                }
                d.changedAt.push_back(mid);
                return d;
            }

            // Huella de la parte jugable, para no repetir versiones ni dejar una igual a la original.
            using Signature = std::vector<std::tuple<int, int, int, int>>;
            static Signature signatureOf(Draft const& d) {
                Signature s;
                for (auto const& p : d.pieces) {
                    if (!isGameplay(kindOf(p.obj.id))) continue;
                    s.emplace_back(
                        p.obj.id, static_cast<int>(std::lround(p.obj.x / 5.f)),
                        static_cast<int>(std::lround(p.obj.y / 5.f)), static_cast<int>(std::lround(p.obj.rot))
                    );
                }
                std::sort(s.begin(), s.end());
                s.erase(std::unique(s.begin(), s.end()), s.end());
                return s;
            }

            Draft freshDraft() const {
                Draft d;
                for (int i : m_nearby) {
                    auto k = kindOf(m_objs[i].id);
                    if (k == Kind::Trigger || k == Kind::Coin) continue;
                    d.pieces.push_back({ m_objs[i], i });
                }
                return d;
            }

        private:
            std::vector<Obj> const& m_objs;
            std::vector<int> m_nearby;
            float m_x0, m_focusY;
            std::mt19937& m_rng;
            std::vector<Unit> m_units;

            bool editable(int i) const {
                auto const& o = m_objs[i];
                // Los objetos con grupo dependen de triggers del nivel: mejor no tocarlos.
                return !o.grouped && o.x >= m_x0 && o.x <= m_x0 + ZONE_WIDTH &&
                    std::fabs(o.y - m_focusY) <= REACH_Y;
            }

            void findUnits() {
                std::unordered_set<int> used;
                // Un objeto agrupado encima de otro editable lo haría verse a medias: se descarta la pieza.
                for (int i : m_nearby) {
                    auto kind = kindOf(m_objs[i].id);
                    if (!isAnchor(kind) || !this->editable(i) || used.contains(i)) continue;
                    if (OTHER_PORTALS.contains(m_objs[i].id)) continue;
                    Unit u { { i }, kind, m_objs[i].x, m_objs[i].y };
                    bool clean = true;
                    for (int j : m_nearby) {
                        if (j == i) continue;
                        auto k = kindOf(m_objs[j].id);
                        if (k == Kind::Trigger || k == Kind::Coin || k == Kind::Solid) continue;
                        if (std::fabs(m_objs[j].x - u.x) > 6.f || std::fabs(m_objs[j].y - u.y) > 10.f) continue;
                        if (used.contains(j)) { clean = false; break; }
                        if (m_objs[j].grouped) { clean = false; break; }
                        u.objs.push_back(j);
                    }
                    if (!clean) continue;
                    used.insert(u.objs.begin(), u.objs.end());
                    m_units.push_back(std::move(u));
                }
                // Bloques: solo piezas sueltas (nada encima ni pegado arriba), que son las que se reconocen.
                for (int i : m_nearby) {
                    if (kindOf(m_objs[i].id) != Kind::Solid || !this->editable(i) || used.contains(i)) continue;
                    auto const& o = m_objs[i];
                    bool alone = true;
                    for (int j : m_nearby) {
                        if (j == i) continue;
                        auto k = kindOf(m_objs[j].id);
                        if (k == Kind::Trigger) continue;
                        float dx = std::fabs(m_objs[j].x - o.x), dy = m_objs[j].y - o.y;
                        if (dx < 12.f && dy > -12.f && dy < 45.f) { alone = false; break; }
                    }
                    if (alone) m_units.push_back({ { i }, Kind::Solid, o.x, o.y });
                }
            }

            static Draft::Piece* find(Draft& d, int source) {
                for (auto& p : d.pieces) if (p.source == source) return &p;
                return nullptr;
            }

            // ¿Sigue la pieza tal cual estaba?
            static bool intact(Draft& d, Unit const& u) {
                auto* p = find(d, u.objs.front());
                return p && !p->changed;
            }

            static void eraseUnit(Draft& d, Unit const& u) {
                std::erase_if(d.pieces, [&](Draft::Piece const& p) {
                    return p.source >= 0 && std::find(u.objs.begin(), u.objs.end(), p.source) != u.objs.end();
                });
                d.touched.insert(u.objs.begin(), u.objs.end());
                d.changedAt.push_back(u.x);
            }

            static bool freeAt(Draft const& d, float x, float y, Unit const* ignore = nullptr) {
                for (auto const& p : d.pieces) {
                    if (!isGameplay(kindOf(p.obj.id))) continue;
                    if (ignore && p.source >= 0 &&
                        std::find(ignore->objs.begin(), ignore->objs.end(), p.source) != ignore->objs.end()) continue;
                    if (std::fabs(p.obj.x - x) < 20.f && std::fabs(p.obj.y - y) < 20.f) return false;
                }
                return true;
            }

            static bool solidAt(Draft const& d, float x, float y) {
                for (auto const& p : d.pieces) {
                    if (kindOf(p.obj.id) != Kind::Solid) continue;
                    if (std::fabs(p.obj.x - x) < 16.f && std::fabs(p.obj.y - y) < 18.f) return true;
                }
                return false;
            }

            // Que un pincho movido no quede flotando de forma sospechosa.
            bool supported(Draft const& d, Unit const& u, float x, float y) const {
                if (u.kind != Kind::Hazard) return true;
                auto const& o = m_objs[u.objs.front()];
                int r = ((static_cast<int>(std::lround(o.rot)) % 360) + 360) % 360;
                bool hadFloor = this->originalSolid(o.x, o.y - GRID), hadRoof = this->originalSolid(o.x, o.y + GRID);
                if (r == 0 && o.y <= 16.f) return y == o.y;
                if (r == 0 && hadFloor) return solidAt(d, x, y - GRID);
                if (r == 180 && hadRoof) return solidAt(d, x, y + GRID);
                return true;
            }

            bool originalSolid(float x, float y) const {
                for (int i : m_nearby) {
                    auto const& o = m_objs[i];
                    if (kindOf(o.id) == Kind::Solid && std::fabs(o.x - x) < 16.f && std::fabs(o.y - y) < 18.f) return true;
                }
                return false;
            }

            bool inside(float x, float y) const {
                return x >= m_x0 && x <= m_x0 + ZONE_WIDTH && y >= 5.f && std::fabs(y - m_focusY) <= REACH_Y + 15.f;
            }

            bool moveUnit(Draft& d, Unit const& u, float dx, float dy) {
                float nx = u.x + dx, ny = u.y + dy;
                if (!this->inside(nx, ny) || !freeAt(d, nx, ny, &u) || !this->supported(d, u, nx, ny)) return false;
                for (int s : u.objs) {
                    if (auto* p = find(d, s)) {
                        p->obj.setPos(p->obj.x + dx, p->obj.y + dy);
                        p->changed = true;
                    }
                }
                d.touched.insert(u.objs.begin(), u.objs.end());
                d.changedAt.push_back(std::min(u.x, nx));
                return true;
            }

            bool cloneUnit(Draft& d, Unit const& u, float dx, float dy) {
                float nx = u.x + dx, ny = u.y + dy;
                if (!this->inside(nx, ny) || !freeAt(d, nx, ny) || !this->supported(d, u, nx, ny)) return false;
                for (int s : u.objs) {
                    Obj copy = m_objs[s];
                    copy.setPos(copy.x + dx, copy.y + dy);
                    d.pieces.push_back({ std::move(copy), -1, true });
                }
                d.changedAt.push_back(nx);
                return true;
            }

            bool retypeUnit(Draft& d, Unit const& u, int newId, float dy) {
                auto* p = find(d, u.objs.front());
                if (!p) return false;
                p->obj.setId(newId);
                p->obj.setPos(p->obj.x, p->obj.y + dy);
                p->changed = true;
                // Si había copias superpuestas del mismo objeto o adornos, se quitan.
                std::erase_if(d.pieces, [&](Draft::Piece const& q) {
                    return q.source >= 0 && q.source != u.objs.front() &&
                        std::find(u.objs.begin(), u.objs.end(), q.source) != u.objs.end();
                });
                d.touched.insert(u.objs.begin(), u.objs.end());
                d.changedAt.push_back(u.x);
                return true;
            }

            bool randomChange(Draft& d) {
                std::vector<Unit const*> options;
                for (auto const& u : m_units) {
                    if (!intact(d, u)) continue;
                    // Los bloques salen menos que pinchos, orbes y portales.
                    int weight = u.kind == Kind::Solid ? 1 : (u.kind == Kind::Hazard ? 3 : 4);
                    options.insert(options.end(), weight, &u);
                }
                if (options.empty()) return false;
                Unit const& u = *pick(options, m_rng);
                float side = chance(0.5, m_rng) ? GRID : -GRID;

                switch (u.kind) {
                    case Kind::Hazard: {
                        double r = std::uniform_real_distribution<>(0, 1)(m_rng);
                        if (r < 0.35) return this->cloneUnit(d, u, side, 0.f);
                        if (r < 0.60) return this->moveUnit(d, u, side * (chance(0.5, m_rng) ? 1.f : 2.f), 0.f);
                        if (r < 0.80 && std::lround(m_objs[u.objs.front()].rot) % 360 == 0) {
                            // pincho grande <-> pequeño, apoyados en la misma base
                            if (m_objs[u.objs.front()].id == 8) return this->retypeUnit(d, u, 39, -9.f);
                            if (m_objs[u.objs.front()].id == 39) return this->retypeUnit(d, u, 8, 9.f);
                        }
                        eraseUnit(d, u);
                        return true;
                    }
                    case Kind::Orb: {
                        double r = std::uniform_real_distribution<>(0, 1)(m_rng);
                        if (r < 0.40) return this->retypeToSibling(d, u);
                        if (r < 0.70) return this->moveUnit(d, u, 0.f, side * 1.5f);
                        if (r < 0.85) return this->moveUnit(d, u, side * 1.5f, 0.f);
                        eraseUnit(d, u);
                        return true;
                    }
                    case Kind::Pad: {
                        double r = std::uniform_real_distribution<>(0, 1)(m_rng);
                        if (r < 0.55) return this->retypeToSibling(d, u);
                        if (r < 0.75) return this->moveUnit(d, u, side, 0.f);
                        eraseUnit(d, u);
                        return true;
                    }
                    case Kind::Portal:
                        return this->retypeToSibling(d, u);
                    case Kind::Solid:
                        if (chance(0.35, m_rng) && u.y > 20.f) { eraseUnit(d, u); return true; }
                        if (chance(0.5, m_rng)) return this->cloneUnit(d, u, 0.f, GRID);
                        return this->moveUnit(d, u, 0.f, u.y > 40.f ? side : GRID);
                    default:
                        return false;
                }
            }

            bool retypeToSibling(Draft& d, Unit const& u) {
                int id = m_objs[u.objs.front()].id;
                auto const* family = familyOf(id);
                if (!family) return false;
                // Los tipos raros (swing, araña...) cantarían demasiado en niveles clásicos.
                size_t usual = std::min<size_t>(family->size(), family == &MODE_PORTALS ? 5 : 4);
                std::vector<int> others;
                for (size_t i = 0; i < usual; i++) if ((*family)[i] != id) others.push_back((*family)[i]);
                return !others.empty() && this->retypeUnit(d, u, pick(others, m_rng), 0.f);
            }
        };
    }

    Kind kindOf(int id) {
        if (TRIGGERS.contains(id)) return Kind::Trigger;
        if (HAZARDS.contains(id)) return Kind::Hazard;
        if (GROUND_SPIKES.contains(id)) return Kind::Spikes;
        if (SOLIDS.contains(id)) return Kind::Solid;
        if (id == 142 || id == 1329) return Kind::Coin;
        if (has(ORBS, id)) return Kind::Orb;
        if (has(PADS, id)) return Kind::Pad;
        if (familyOf(id) || OTHER_PORTALS.contains(id)) return Kind::Portal;
        return Kind::Deco;
    }

    std::optional<Obj> Obj::parse(std::string_view text) {
        Obj o;
        size_t pos = 0;
        auto next = [&]() -> std::optional<std::string_view> {
            if (pos > text.size()) return std::nullopt;
            size_t comma = text.find(',', pos);
            if (comma == std::string_view::npos) comma = text.size();
            auto part = text.substr(pos, comma - pos);
            pos = comma + 1;
            return part;
        };
        while (auto key = next()) {
            auto value = next();
            if (!value) break;
            int k = 0;
            auto [ptr, ec] = std::from_chars(key->data(), key->data() + key->size(), k);
            if (ec != std::errc() || ptr != key->data() + key->size()) return std::nullopt;
            o.props.emplace_back(k, std::string(*value));
        }
        auto* id = o.get(1);
        if (!id) return std::nullopt;
        o.id = static_cast<int>(toFloat(*id));
        if (auto* v = o.get(2)) o.x = toFloat(*v);
        if (auto* v = o.get(3)) o.y = toFloat(*v);
        if (auto* v = o.get(6)) o.rot = toFloat(*v);
        auto* single = o.get(33);
        auto* many = o.get(57);
        o.grouped = (single && *single != "0") || (many && !many->empty() && *many != "0");
        return o;
    }

    std::string Obj::str() const {
        std::string out;
        for (auto const& [k, v] : props) {
            if (!out.empty()) out += ',';
            out += std::to_string(k);
            out += ',';
            out += v;
        }
        return out;
    }

    std::string const* Obj::get(int key) const {
        for (auto const& [k, v] : props) if (k == key) return &v;
        return nullptr;
    }

    void Obj::set(int key, std::string value) {
        for (auto& [k, v] : props) {
            if (k == key) { v = std::move(value); return; }
        }
        props.emplace_back(key, std::move(value));
    }

    void Obj::setId(int newId) { id = newId; this->set(1, std::to_string(newId)); }

    void Obj::setPos(float nx, float ny) {
        x = nx;
        y = ny;
        this->set(2, number(nx));
        this->set(3, number(ny));
    }

    GenResult generate(std::string const& level, GenOptions const& options, std::mt19937& rng) {
        GenResult result;
        result.level = level;

        // --- Leer el nivel -------------------------------------------------
        std::vector<std::string_view> parts;
        std::string_view all = level;
        for (size_t pos = 0; pos <= all.size();) {
            size_t semi = all.find(';', pos);
            if (semi == std::string_view::npos) semi = all.size();
            parts.push_back(all.substr(pos, semi - pos));
            pos = semi + 1;
        }
        if (parts.size() < 50) return result;

        std::vector<Obj> objs;
        std::vector<int> partIndex;
        std::unordered_set<int> usedGroups;
        float maxX = 0.f;
        for (size_t i = 1; i < parts.size(); i++) {
            if (parts[i].empty()) continue;
            auto o = Obj::parse(parts[i]);
            if (!o) continue;
            // Cualquier grupo mencionado (también como destino de un trigger) queda reservado.
            for (auto const& [k, v] : o->props) {
                if (k != 33 && k != 57 && k != 51 && k != 71) continue;
                for (size_t p = 0; p < v.size();) {
                    size_t dot = std::min(v.find('.', p), v.size());
                    usedGroups.insert(static_cast<int>(toFloat(std::string_view(v).substr(p, dot - p))));
                    p = dot + 1;
                }
            }
            maxX = std::max(maxX, o->x);
            objs.push_back(std::move(*o));
            partIndex.push_back(static_cast<int>(i));
        }

        std::vector<int> byX(objs.size());
        for (size_t i = 0; i < byX.size(); i++) byX[i] = static_cast<int>(i);
        std::stable_sort(byX.begin(), byX.end(), [&](int a, int b) { return objs[a].x < objs[b].x; });
        auto inRange = [&](float a, float b) {
            auto lo = std::lower_bound(byX.begin(), byX.end(), a, [&](int i, float v) { return objs[i].x < v; });
            auto hi = std::upper_bound(byX.begin(), byX.end(), b, [&](float v, int i) { return v < objs[i].x; });
            return std::vector<int>(lo, hi);
        };

        int nextGroup = MAX_GROUP;
        auto newGroup = [&]() {
            while (nextGroup > 0 && usedGroups.contains(nextGroup)) nextGroup--;
            return nextGroup--;
        };

        // --- Escoger zonas -------------------------------------------------
        // Se reparte el nivel en tantos tramos como zonas se quieren y se busca un buen
        // sitio en cada uno, para que las anomalías puedan salir en cualquier parte.
        float from = START_MARGIN, to = maxX - END_MARGIN - ZONE_WIDTH;
        if (to <= from) return result;
        int slots = std::clamp(static_cast<int>((to - from) / (ZONE_WIDTH + ZONE_GAP)), 1, options.poolSize);
        float slotWidth = (to - from) / slots;

        std::vector<std::string> extra;
        std::vector<std::pair<int, int>> regroup;  // objeto original -> grupo
        float lastEnd = -1e9f;

        for (int slot = 0; slot < slots; slot++) {
            float a = from + slot * slotWidth, b = a + slotWidth;
            std::vector<float> starts;
            for (float x = std::ceil(a / GRID) * GRID; x < b; x += GRID) {
                if (x >= lastEnd + ZONE_GAP) starts.push_back(x);
            }
            std::shuffle(starts.begin(), starts.end(), rng);

            for (float x0 : starts) {
                auto nearby = inRange(x0 - VIEW_X, x0 + ZONE_WIDTH + VIEW_X);

                // Altura de la acción: la mediana de los objetos importantes.
                std::vector<float> ys;
                for (int i : nearby) {
                    if (isAnchor(kindOf(objs[i].id)) && !objs[i].grouped && objs[i].x >= x0 && objs[i].x <= x0 + ZONE_WIDTH) {
                        ys.push_back(objs[i].y);
                    }
                }
                if (ys.size() < 2) continue;
                std::nth_element(ys.begin(), ys.begin() + ys.size() / 2, ys.end());
                float focusY = ys[ys.size() / 2];

                std::erase_if(nearby, [&](int i) { return std::fabs(objs[i].y - focusY) > VIEW_Y; });
                ZoneBuilder builder(objs, nearby, x0, focusY, rng);
                if (builder.unitCount() < 2) continue;

                // Versiones falsas, todas distintas entre sí y de la original.
                std::vector<ZoneBuilder::Signature> seen { ZoneBuilder::signatureOf(builder.freshDraft()) };
                std::vector<Draft> drafts;
                for (int tries = 0; tries < 60 && static_cast<int>(drafts.size()) < options.fakes; tries++) {
                    auto d = builder.makeFake(options.changes);
                    if (!d) continue;
                    auto sig = ZoneBuilder::signatureOf(*d);
                    if (std::find(seen.begin(), seen.end(), sig) != seen.end()) continue;
                    seen.push_back(std::move(sig));
                    drafts.push_back(std::move(*d));
                }
                if (static_cast<int>(drafts.size()) < options.fakes) continue;
                Draft corrupted = builder.makeCorrupted();

                // Todo original que cambie en alguna versión se controla con un grupo.
                std::set<int> affected = corrupted.touched;
                for (auto const& d : drafts) affected.insert(d.touched.begin(), d.touched.end());

                Zone zone;
                zone.x0 = x0;
                zone.x1 = x0 + ZONE_WIDTH;
                zone.focusY = focusY;
                zone.originalMinY = 1e9f;
                zone.original.group = newGroup();
                for (int i : affected) {
                    regroup.emplace_back(i, zone.original.group);
                    zone.original.preview.push_back(previewOf(objs[i]));
                    zone.originalMinY = std::min(zone.originalMinY, objs[i].y);
                }
                for (int i : nearby) {
                    if (affected.contains(i)) continue;
                    auto k = kindOf(objs[i].id);
                    if (k == Kind::Trigger || k == Kind::Coin) continue;
                    zone.common.push_back(previewOf(objs[i]));
                }

                auto emit = [&](Draft const& d) {
                    Variant v;
                    v.group = newGroup();
                    v.diffX = *std::min_element(d.changedAt.begin(), d.changedAt.end());
                    for (auto const& p : d.pieces) {
                        // Lo que no cambia en ninguna versión sigue siendo el objeto original.
                        if (p.source >= 0 && !affected.contains(p.source)) continue;
                        Obj copy = p.obj;
                        copy.set(57, std::to_string(v.group));
                        extra.push_back(copy.str());
                        v.preview.push_back(previewOf(copy));
                    }
                    return v;
                };
                zone.corrupted = emit(corrupted);
                for (auto const& d : drafts) zone.fakes.push_back(emit(d));

                lastEnd = zone.x1;
                result.zones.push_back(std::move(zone));
                break;
            }
        }
        if (result.zones.empty()) return result;

        // --- Volver a montar el texto del nivel ------------------------------
        std::vector<std::string> replaced(parts.size());
        for (auto [i, group] : regroup) {
            Obj copy = objs[i];
            copy.set(57, std::to_string(group));
            replaced[partIndex[i]] = copy.str();
        }
        std::string out;
        out.reserve(level.size() + extra.size() * 40);
        out += parts[0];
        out += ';';
        for (size_t i = 1; i < parts.size(); i++) {
            if (parts[i].empty()) continue;
            if (replaced[i].empty()) out += parts[i];
            else out += replaced[i];
            out += ';';
        }
        for (auto const& e : extra) {
            out += e;
            out += ';';
        }
        result.level = std::move(out);
        return result;
    }

    std::vector<int> pickZones(int poolSize, int count, std::mt19937& rng) {
        std::vector<int> all(std::max(poolSize, 0));
        for (int i = 0; i < static_cast<int>(all.size()); i++) all[i] = i;
        std::shuffle(all.begin(), all.end(), rng);
        all.resize(std::min<size_t>(all.size(), std::max(count, 0)));
        std::sort(all.begin(), all.end());
        return all;
    }
}
