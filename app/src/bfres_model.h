// SPDX-License-Identifier: GPL-3.0-or-later
// A minimal reader for the game's model files (Switch BFRES 0.5, as in Mario Kart 8 Deluxe): models, bones, shapes (first level of
// detail), materials and their texture names, and the textures in the file's BNTX. Used by the Mii racer suit and the kart pictures.
// Offsets were found by reading the game's files against a full BFRES library's output (bone positions, skin indices, shape sizes).
#pragma once

#include <array>
#include <vector>

#include <QByteArray>
#include <QImage>
#include <QMatrix4x4>
#include <QString>
#include <QStringList>

#include "soft_raster.h"

namespace Bfres {

struct File {
    QByteArray d;
    quint16 U16(qint64 o) const;
    quint32 U32(qint64 o) const;
    quint64 U64(qint64 o) const;
    qint64 Off(qint64 o) const { return static_cast<qint64>(U64(o)); }
    float F(qint64 o) const;
    QString Str(qint64 o) const;
    bool Valid() const { return d.size() > 0xc0 && d.startsWith("FRES    "); }
    qint64 BufferBase() const { return Off(Off(0x90) + 8); }
    int Models() const;
    /// FMDL record position of model `i` / of the model named `name`; -1 when there is none.
    qint64 ModelAt(int i) const;
    qint64 Model(const QString& name) const;
    QString ModelName(qint64 model) const { return Str(Off(model + 0x10)); }
};

struct Bone {
    QString name;
    int parent = -1;
    QMatrix4x4 world; ///< bind pose, model space
};
std::vector<Bone> Bones(const File& f, qint64 model);
/// Skin matrix index -> bone.
std::vector<int> MatrixBones(const File& f, qint64 model);

struct Shape {
    QString name;
    int material = 0, bone = 0, skin_count = 0;
    SoftRaster::Mesh mesh;                    ///< as stored (bone space when skin_count is 0 or 1)
    std::vector<std::array<int, 4>> index;    ///< skin: matrix indices
    std::vector<std::array<float, 4>> weight;
};
int Shapes(const File& f, qint64 model);
/// Shape `i` of the model, level of detail 0. False when it is not in a layout this reader knows.
bool ReadShape(const File& f, qint64 model, int i, Shape* out);
/// The shape's mesh in model space: rigid shapes are moved by their bone, smooth-skinned ones blended by their weights.
SoftRaster::Mesh InModelSpace(const Shape& s, const std::vector<Bone>& bones, const std::vector<int>& matrix_bones);

struct Material {
    QString name;
    QStringList textures; ///< texture names in sampler order
};
std::vector<Material> Materials(const File& f, qint64 model);

SoftRaster::Mesh Transformed(const SoftRaster::Mesh& in, const QMatrix4x4& m);

/// The file, Yaz0-decoded when it is compressed. Empty when it cannot be read.
QByteArray ReadSzs(const QString& path);
/// The named texture of the file's BNTX (a BFRES with textures or a plain BNTX), RGBA8888; null when it is missing or its format is
/// not decoded. Normal maps (BC5) come back with x, y in red and green.
QImage Texture(const QByteArray& file_with_bntx, const QString& name);
/// Names of the textures in the file's BNTX.
QStringList TextureNames(const QByteArray& file_with_bntx);

} // namespace Bfres
