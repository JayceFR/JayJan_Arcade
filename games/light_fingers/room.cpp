#include "room.hpp"

#include <algorithm>
#include <cmath>

// raylib's own header, not ours to fix: don't show its warnings
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <raymath.h>
#pragma GCC diagnostic pop

namespace light_fingers {
namespace {

// What a surface is made of. The shader paints it.
enum Stuff { kMarble = 0, kWallpaper = 1, kWallTop = 2, kPlain = 3, kCarpet = 4, kGrass = 5 };

constexpr const char* kVertexShader = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
out vec3 at;
out vec3 normal;
flat out int stuff;
out vec4 color;
void main() {
    at = vertexPosition;
    normal = vertexNormal;
    stuff = int(vertexTexCoord.x + 0.5);
    color = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

// Runs on the graphics card, for every pixel of the building.
constexpr const char* kFragmentShader = R"(#version 330
in vec3 at;
in vec3 normal;
flat in int stuff;
in vec4 color;
uniform sampler2D texture0;  // the torches' light
uniform sampler2D texture1;  // how high everything is
uniform float time;
uniform float alarm;  // 0 or 1
out vec4 result;

const vec2 kSize = vec2(32.0, 16.0);
const vec2 kMoon = vec2(-0.75, -0.66);  // where the moon stands

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float height(vec2 p) { return texture(texture1, p / kSize).r; }

void main() {
    vec2 p = at.xz;
    vec3 base = color.rgb;
    float shine = 0.0;
    int made_of = stuff;  // for the characters, see View

    if (stuff == 0) {  // polished marble in two colours
        vec2 tile = floor(p);
        bool even = mod(tile.x + tile.y, 2.0) < 0.5;
        base = even ? vec3(0.60, 0.55, 0.52) : vec3(0.36, 0.31, 0.36);
        // Every wing has its own colour, so you always know where you are
        float wing = smoothstep(5.0, 9.0, abs(p.x - 16.0));
        vec3 side = p.x < 16.0 ? (even ? vec3(0.36, 0.60, 0.60) : vec3(0.18, 0.34, 0.40)) : (even ? vec3(0.66, 0.48, 0.42) : vec3(0.42, 0.24, 0.27));
        base = mix(base, side, wing * 0.8);
        // A star in the floor of the big hall
        vec2 star = p - vec2(16.0, 4.0);
        float far = length(star), angle = atan(star.y, star.x);
        float points = 1.25 + 0.75 * cos(angle * 8.0);
        if (far < 2.5) base = far < points ? vec3(0.85, 0.62, 0.28) : vec3(0.20, 0.25, 0.50);
        if (abs(far - 2.6) < 0.2) base = vec3(0.80, 0.70, 0.55);
        // The long carpet from one end to the other
        float across = abs(p.y - 8.0);
        if (across < 0.95 && p.x > 1.5 && p.x < 30.5) {
            base = mod(floor(p.x * 1.0) + floor(across * 2.0), 2.0) < 0.5 ? vec3(0.24, 0.26, 0.62) : vec3(0.18, 0.18, 0.48);
            if (across > 0.6) { base = vec3(0.88, 0.64, 0.30); made_of = 11; }
        }
        base += 0.08 * (hash(tile) - 0.5);
        shine = 0.35;
    } else if (stuff == 1) {  // wallpaper above, wood below, gold in between
        float along = abs(normal.x) > 0.5 ? at.z : at.x;
        float up = at.y / color.a / 0.9;
        vec2 grid = vec2(along * 4.0, at.y * 5.0);
        vec2 leaf = abs(fract(grid) - 0.5);
        float pattern = smoothstep(0.42, 0.34, leaf.x + leaf.y);
        base = mix(vec3(0.42, 0.13, 0.27), vec3(0.56, 0.20, 0.34), pattern);
        if (up < 0.36) {
            float panel = abs(fract(along * 2.0) - 0.5);
            base = vec3(0.40, 0.24, 0.17) * (panel > 0.42 ? 0.65 : 1.0);
        }
        if (abs(up - 0.38) < 0.035 || up > 0.94) base = vec3(0.86, 0.64, 0.28);
    } else if (stuff == 2) {  // the top of a wall, with a light edge
        bool beside = min(height(p + vec2(0.2, 0)), height(p - vec2(0.2, 0))) < 0.15;
        bool across = min(height(p + vec2(0, 0.3)), height(p - vec2(0, 0.3))) < 0.15;
        base = beside || across ? vec3(0.85, 0.62, 0.95) : vec3(0.36, 0.25, 0.52);
        made_of = across ? 6 : beside ? 7 : 2;
    } else if (stuff == 4) {  // the carpet of the hideout
        vec2 local = abs((p - vec2(16.0, 14.0)) / vec2(2.0, 1.0));
        float far = max(local.x - 0.0, local.y);
        float border = max((abs(p.x - 16.0) - 1.0), abs(p.y - 14.0));  // same width all round
        base = vec3(0.68, 0.12, 0.18);
        vec2 star = abs(fract(p * 2.0) - 0.5);
        if (star.x + star.y < 0.2) base = vec3(0.93, 0.68, 0.30);
        if (border > 0.72) base = vec3(0.93, 0.68, 0.30);
        if (border > 0.80) base = vec3(0.18, 0.20, 0.45);
        if (border > 0.93) base = vec3(0.93, 0.80, 0.55);
        base *= 0.92 + 0.08 * noise(p * 40.0);
    } else if (stuff == 5 && p.y > 16.95) {  // the street, with a dashed line in the middle
        base = vec3(0.17, 0.17, 0.24) * (0.8 + 0.4 * noise(p * 6.0));
        made_of = 8;
        if (abs(p.y - 17.85) < 0.2 && fract(p.x / 2.0) < 0.5) { base = vec3(0.85, 0.80, 0.60); made_of = 11; }
    } else if (stuff == 5 && p.y > 16.1) {  // the pavement
        base = mod(floor(p.x) , 2.0) < 0.5 ? vec3(0.42, 0.40, 0.48) : vec3(0.35, 0.33, 0.42);
        made_of = 9;
    } else if (stuff == 5) {  // the garden
        base = mix(vec3(0.10, 0.22, 0.17), vec3(0.17, 0.33, 0.22), noise(p * 1.5) * 0.6 + noise(p * 14.0) * 0.4);
        base *= 1.35;
        float bed = noise(p * 0.8 + 11.0), flower = hash(floor(p * vec2(4.2, 2.6)));  // flower beds
        if (bed > 0.55 && flower > 0.62) {
            base = flower > 0.88 ? vec3(0.95, 0.45, 0.65) : flower > 0.75 ? vec3(0.95, 0.80, 0.35) : vec3(0.70, 0.60, 1.0);
            made_of = 10;
        }
    }

    // The moon comes in from the top left. Walls throw long soft shadows.
    float moon = max(0.0, dot(normal, normalize(vec3(kMoon.x, 1.1, kMoon.y))));
    float shadow = 0.0;
    if (stuff == 0 || stuff == 4) {
        for (int i = 1; i <= 12; ++i) {
            float away = float(i) * 0.09;
            shadow = max(shadow, smoothstep(0.0, 0.18, height(p + kMoon * away) - away * 1.0));
        }
        // It's darker in corners and right next to walls
        float near = 0.0;
        for (int i = 0; i < 8; ++i) {
            float angle = float(i) * 0.7854;
            near += height(p + 0.22 * vec2(cos(angle), sin(angle)));
        }
        base *= 1.0 - 0.35 * min(1.0, near / 4.0);
    }
    // Windows in the roof: the moonlight falls in wide stripes
    float window = 0.72 + 0.28 * smoothstep(0.2, 0.5, abs(fract((p.x + p.y * 0.7) / 7.0) - 0.5) * 2.0);
    vec3 light = vec3(0.20, 0.20, 0.31) + vec3(0.25, 0.32, 0.50) * moon * window * (1.0 - 0.8 * shadow);

    // Torches: a wall is lit like the floor right in front of it
    vec2 spot = p + normal.xz * 0.2;
    vec3 torch = texture(texture0, spot / kSize).rgb * 0.2;
    for (int i = 0; i < 8; ++i) {  // the average of a few points close by: soft edges
        float angle = float(i) * 0.7854 + 0.3;
        torch += texture(texture0, (spot + 0.11 * vec2(cos(angle), sin(angle))) / kSize).rgb * 0.1;
    }
    if (stuff == 2) torch *= 0.25;
    if (stuff == 5) torch *= 0.0;
    light += torch * 2.4;

    // Street lamps shine on the pavement and the front of the museum
    if (at.z > 15.5) {
        for (int i = 0; i < 4; ++i) {
            vec3 way = vec3(i == 0 ? 3.0 : i == 1 ? 11.5 : i == 2 ? 20.5 : 29.0, 1.8, 16.8) - at;
            light += vec3(1.0, 0.80, 0.45) * 2.6 * max(0.15, dot(normal, normalize(way))) / (1.0 + 0.55 * dot(way, way));
        }
    }
    // Alarm: the walls flash. The floor stays as it is, there the light matters
    if (alarm > 0.5 && (stuff == 1 || stuff == 2)) light += vec3(0.9, 0.05, 0.08) * (0.5 + 0.5 * sin(time * 8.0 + p.x * 0.25));

    // The two lanterns of the hideout
    for (int i = 0; i < 2; ++i) {
        vec3 lamp = vec3(i == 0 ? 13.95 : 18.05, 0.7, 14.75);
        vec3 way = lamp - at;
        float far = length(way);
        float flicker = 0.92 + 0.08 * sin(time * 7.0 + float(i) * 2.0) * sin(time * 3.1);
        light += vec3(1.0, 0.55, 0.22) * flicker * (0.35 + 0.65 * max(0.0, dot(normal, way / far))) * 1.3 / (1.0 + far * far * 0.9);
    }

    vec3 seen = base * light;
    seen += shine * light * light * 0.05 * noise(p * 0.7 + 3.0);
    seen = seen * (1.0 + 0.12 * seen) / (1.0 + 0.42 * seen);  // bright light doesn't burn out
    result = vec4(seen, (float(made_of) + 0.5) / 16.0);
}
)";

// Collects the corners of flat pieces, and makes a mesh out of them.
class Builder {
public:
    // Four corners in a circle
    void piece(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 normal, Stuff stuff, Color color = WHITE) {
        for (const Vector3 corner : {a, b, c, a, c, d}) {
            positions_.insert(positions_.end(), {corner.x, corner.y, corner.z});
            normals_.insert(normals_.end(), {normal.x, normal.y, normal.z});
            stuff_.insert(stuff_.end(), {static_cast<float>(stuff), 0});
            colors_.insert(colors_.end(), {color.r, color.g, color.b, color.a});
        }
    }
    void top(float x, float z, float width, float depth, float y, Stuff stuff, Color color = WHITE) {
        piece({x, y, z}, {x, y, z + depth}, {x + width, y, z + depth}, {x + width, y, z}, {0, 1, 0}, stuff, color);
    }
    void front(float x, float z, float width, float y, float height, Stuff stuff, Color color = WHITE) {
        piece({x, y + height, z}, {x, y, z}, {x + width, y, z}, {x + width, y + height, z}, {0, 0, 1}, stuff, color);
    }
    void side(float x, float z, float depth, float y, float height, float way, Stuff stuff, Color color = WHITE) {
        piece({x, y + height, z}, {x, y, z}, {x, y, z + depth}, {x, y + height, z + depth}, {way, 0, 0}, stuff, color);
    }
    // A block without its back and bottom: we never see those
    void block(float x, float z, float width, float depth, float y, float height, Color color) {
        top(x, z, width, depth, y + height, kPlain, color);
        front(x, z + depth, width, y, height, kPlain, color);
        side(x, z, depth, y, height, -1, kPlain, color);
        side(x + width, z, depth, y, height, 1, kPlain, color);
    }

    Mesh build() const {
        Mesh mesh{};
        mesh.vertexCount = static_cast<int>(positions_.size() / 3);
        mesh.triangleCount = mesh.vertexCount / 3;
        mesh.vertices = copy(positions_);  // the mesh owns these: UnloadMesh frees them
        mesh.normals = copy(normals_);
        mesh.texcoords = copy(stuff_);
        mesh.colors = copy(colors_);
        UploadMesh(&mesh, false);
        return mesh;
    }

private:
    template <typename T>
    static T* copy(const std::vector<T>& from) {
        auto* memory = static_cast<T*>(MemAlloc(static_cast<unsigned int>(from.size() * sizeof(T))));
        std::copy(from.begin(), from.end(), memory);
        return memory;
    }
    std::vector<float> positions_, normals_, stuff_;
    std::vector<unsigned char> colors_;
};

float height_of(const Museum& museum, int x, int y) {
    switch (museum.at(x, y)) {
        case Tile::Wall: return y == Museum::kHeight - 1 ? Room::kFrontHeight : Room::kWallHeight;  // low, or it hides us
        case Tile::Exhibit: return Room::kPedestal;
        case Tile::Floor:
        case Tile::Hideout: break;
    }
    return 0;
}

}  // namespace

Color torch_color(const Guard& guard) {
    if (guard.mood == Mood::Chase) return {255, 60, 50, 255};
    if (guard.mood == Mood::Curious || guard.notice > 0) return {255, 150, 40, 255};
    return {255, 208, 112, 255};
}

Room::Room(const Museum& museum) : torches_(static_cast<std::size_t>(kColumns * kRows), BLACK) {
    Builder build;
    build.top(-14, -12, 60, 44, -0.01f, kGrass);
    for (int y = 0; y < Museum::kHeight; ++y) {
        for (int x = 0; x < Museum::kWidth; ++x) {
            const auto left = static_cast<float>(x), back = static_cast<float>(y);
            const Tile tile = museum.at(x, y);
            if (tile == Tile::Floor) build.top(left, back, 1, 1, 0, kMarble);
            if (tile == Tile::Hideout) build.top(left, back, 1, 1, 0, kCarpet);
            if (tile == Tile::Exhibit) {  // a stand of white stone
                build.top(left, back, 1, 1, 0, kMarble);
                build.block(left + 0.04f, back + 0.04f, 0.92f, 0.92f, 0, 0.1f, {165, 160, 185, 255});
                build.block(left + 0.1f, back + 0.1f, 0.8f, 0.8f, 0.1f, kPedestal - 0.17f, {205, 200, 222, 255});
                build.block(left + 0.04f, back + 0.04f, 0.92f, 0.92f, kPedestal - 0.07f, 0.07f, {230, 226, 240, 255});
            }
            if (tile != Tile::Wall) continue;
            const float height = height_of(museum, x, y);
            const Color share = {255, 255, 255, static_cast<unsigned char>(255 * height / kWallHeight)};
            build.top(left, back, 1, 1, height, kWallTop);
            // Only the sides somebody can see
            if (y + 1 == Museum::kHeight || height_of(museum, x, y + 1) < height) build.front(left, back + 1, 1, 0, height, kWallpaper, share);
            if (x == 0 || height_of(museum, x - 1, y) < height) build.side(left, back, 1, 0, height, -1, kWallpaper, share);
            if (x + 1 == Museum::kWidth || height_of(museum, x + 1, y) < height) build.side(left + 1, back, 1, 0, height, 1, kWallpaper, share);
        }
    }
    mesh_ = build.build();

    // How high everything is, for the shadows
    std::vector<Color> heights(torches_.size());
    for (int row = 0; row < kRows; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            const auto value = static_cast<unsigned char>(255 * height_of(museum, column / kDots, row / kDots));
            heights[static_cast<std::size_t>(row * kColumns + column)] = {value, value, value, 255};
        }
    }
    const auto texture = [](std::vector<Color>& pixels) {
        const Image image = {pixels.data(), kColumns, kRows, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        const Texture2D result = LoadTextureFromImage(image);
        SetTextureFilter(result, TEXTURE_FILTER_BILINEAR);  // soft edges
        SetTextureWrap(result, TEXTURE_WRAP_CLAMP);
        return result;
    };
    material_ = LoadMaterialDefault();
    material_.shader = LoadShaderFromMemory(kVertexShader, kFragmentShader);
    material_.maps[MATERIAL_MAP_DIFFUSE].texture = texture(torches_);
    material_.maps[MATERIAL_MAP_SPECULAR].texture = texture(heights);
}

Room::~Room() {
    UnloadMesh(mesh_);
    UnloadMaterial(material_);  // with its shader and textures
}

// The same light that decides who's seen: what looks dark is dark.
void Room::light(const Game& game, float time) {
    std::fill(torches_.begin(), torches_.end(), BLACK);
    int index = 0;
    for (const Guard& guard : game.guards()) {
        const Color color = torch_color(guard);
        const float flicker = 0.95f + 0.05f * std::sin(time * 13 + static_cast<float>(index++) * 2);
        constexpr float reach = rules::kLightLength;
        const auto dot = [](float tiles, int most) { return std::clamp(static_cast<int>(tiles * kDots), 0, most); };
        for (int row = dot(guard.at.y - reach, kRows); row < dot(guard.at.y + reach + 1, kRows); ++row) {
            for (int column = dot(guard.at.x - reach, kColumns); column < dot(guard.at.x + reach + 1, kColumns); ++column) {
                const Vec point = {(static_cast<float>(column) + 0.5f) / kDots, (static_cast<float>(row) + 0.5f) / kDots};
                const float strength = game.light(guard, point) * flicker;
                if (strength <= 0) continue;
                Color& there = torches_[static_cast<std::size_t>(row * kColumns + column)];
                const auto add = [strength](unsigned char& a, unsigned char b) {
                    a = static_cast<unsigned char>(std::min(255.0f, static_cast<float>(a) + strength * static_cast<float>(b)));
                };
                add(there.r, color.r), add(there.g, color.g), add(there.b, color.b);
            }
        }
    }
    UpdateTexture(material_.maps[MATERIAL_MAP_DIFFUSE].texture, torches_.data());
}

void Room::draw(float time, bool alarm) const {
    const float flash = alarm ? 1 : 0;
    SetShaderValue(material_.shader, GetShaderLocation(material_.shader, "alarm"), &flash, SHADER_UNIFORM_FLOAT);
    SetShaderValue(material_.shader, GetShaderLocation(material_.shader, "time"), &time, SHADER_UNIFORM_FLOAT);
    DrawMesh(mesh_, material_, MatrixIdentity());
}

}  // namespace light_fingers
