#pragma once

// Generador de anomalías. Solo usa la librería estándar (nada de Geode ni cocos),
// así que se puede compilar y probar fuera del juego.

#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anomalias {

    // Tipo de objeto a efectos de jugabilidad.
    enum class Kind { Deco, Trigger, Solid, Spikes, Hazard, Orb, Pad, Portal, Coin };

    Kind kindOf(int id);

    // Un objeto del nivel tal y como viene en el texto ("clave,valor,clave,valor...").
    struct Obj {
        std::vector<std::pair<int, std::string>> props;
        int id = 0;
        float x = 0.f;
        float y = 0.f;
        float rot = 0.f;
        bool grouped = false;

        static std::optional<Obj> parse(std::string_view text);
        std::string str() const;
        std::string const* get(int key) const;
        void set(int key, std::string value);
        void setId(int newId);
        void setPos(float nx, float ny);
    };

    // Lo mínimo para dibujar un objeto en las tarjetas.
    struct PreviewObj {
        int id;
        float x, y, rot;
        float scaleX, scaleY;
        bool flipX, flipY;
        Kind kind;
    };

    struct Variant {
        int group = 0;                    // grupo que la enciende o la apaga
        std::vector<PreviewObj> preview;  // solo los objetos propios de esta versión
        float diffX = 0.f;                // X del primer objeto cambiado
    };

    struct Zone {
        float x0 = 0.f, x1 = 0.f;         // límites en X
        float focusY = 0.f;               // altura (en coordenadas del texto) donde está la acción
        float originalMinY = 0.f;         // Y más baja de los objetos originales tocados
        std::vector<PreviewObj> common;   // objetos que no cambian nunca
        Variant original;
        Variant corrupted;                // versión imposible que se ve al llegar
        std::vector<Variant> fakes;       // versiones falsas para las tarjetas

        float midX() const { return (x0 + x1) / 2.f; }
    };

    struct GenOptions {
        int poolSize = 18;    // zonas preparadas; cada intento usa solo unas cuantas
        int fakes = 3;        // versiones falsas por zona
        int changes = 2;      // cambios por versión falsa (menos = más sutil)
    };

    struct GenResult {
        std::string level;        // texto del nivel ya modificado
        std::vector<Zone> zones;  // ordenadas por X
    };

    // `level` es el texto del nivel sin comprimir. Si no se puede hacer nada útil,
    // devuelve el mismo texto y ninguna zona.
    GenResult generate(std::string const& level, GenOptions const& options, std::mt19937& rng);

    // Escoge `count` zonas repartidas por todo el nivel (índices ordenados).
    std::vector<int> pickZones(int poolSize, int count, std::mt19937& rng);
}
