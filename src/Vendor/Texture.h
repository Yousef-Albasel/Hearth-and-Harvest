#pragma once
#include <string>

enum class TextureSampling { Filtered, ColorPalette };

class Texture {

private:
    unsigned int m_RendererID;
    std::string filepath;
    unsigned char* data;
    int m_Width, m_Height, m_BPP;

public:
	Texture(const char* path, TextureSampling sampling = TextureSampling::Filtered);
    // Encoded PNG/JPEG bytes, e.g. a texture embedded in a GLB asset.
    Texture(const unsigned char* encoded, int byteCount);
	~Texture();

	// Non-copyable, movable
	Texture(const Texture&) = delete;
	Texture& operator=(const Texture&) = delete;
	Texture(Texture&& other) noexcept;
	Texture& operator=(Texture&& other) noexcept;
    void Bind(unsigned int slot = 0) const;
    void Unbind() const;
    bool IsLoaded() const { return m_RendererID != 0; }

};

