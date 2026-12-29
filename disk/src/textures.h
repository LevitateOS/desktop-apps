// The fills the BloodLoss look tells kinds and states apart by, where the
// usual looks use colour. Only the names are here; blood/pieces.cpp draws them.
#pragma once

enum class Texture {
    Few,     // sparse dots: nothing to say of it
    Half,    // checker
    Quarter, // dots
    Slash,   // lines to the right
    Back,    // lines to the left
    Rows,
    Columns,
    Grid,
    Dense,
    Solid,
    Missing, // a dashed frame around nothing
};

// The fill of a kind of mess, in the order of messKinds().
inline Texture textureOfKind(int kind)
{
    constexpr Texture kinds[] = {Texture::Half,    Texture::Slash, Texture::Grid, Texture::Rows,
                                 Texture::Columns, Texture::Back,  Texture::Dense};
    return kind >= 0 && kind < 7 ? kinds[kind] : Texture::Few;
}
