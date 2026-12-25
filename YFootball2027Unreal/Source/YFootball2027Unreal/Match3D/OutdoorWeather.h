#pragma once

// Linear color and roughness responses, independent of camera, frame rate and UE.
namespace OutdoorWeather
{
    enum class Surface { None, Roof, Masonry, Glass, Pavement, Marking };
    struct Finish { float Tint, Snow, Roughness; };

    inline Finish Resolve(Surface Type, float DryRoughness, float Wet, float Pack)
    {
        const bool Glass = Type == Surface::Glass;
        const bool Street = Type == Surface::Pavement || Type == Surface::Marking;
        const float Snow = Pack * (Type == Surface::Roof ? .83f : Street ? .69f : 0.f);
        const float Tint = 1.f - Wet * (Glass ? .06f : Street ? .32f : .21f);
        const float Gloss = Glass ? .055f : Street ? .16f : .31f;
        const float Damp = DryRoughness + Wet * ((Gloss < DryRoughness ? Gloss : DryRoughness) - DryRoughness);
        return {Tint, Snow, Damp + Snow * (.88f - Damp)};
    }

    inline float Density(float Dry, float Wind, float Cloud, float Rain, float Snow)
    {
        return Dry + .003f + .008f*Wind + .024f*Cloud + .055f*Rain + .078f*Snow;
    }
}
