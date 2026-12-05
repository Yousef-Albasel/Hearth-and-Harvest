#pragma once
#pragma once
#include <GL/glew.h>
#include<iostream>
#include <vector>
#include<stdexcept>
#include "Window.h"
#include <type_traits>
struct VertexBufferElement
{
	unsigned int type;
	unsigned int count;
	unsigned char normalized;

	static unsigned int GetSizeOfType(unsigned int type) {

		switch (type) {
		case GL_FLOAT:			return 4;
		case GL_UNSIGNED_INT:	return 4;
		case GL_UNSIGNED_BYTE:	return 1;
		}
		ASSERT(false);
		return 0;
	};
};
class VertexBufferLayout {
private:
	std::vector<VertexBufferElement>m_Elements;
	unsigned int m_Stride;
public:
	VertexBufferLayout() :m_Stride(0) {};
template<typename T>
void Push(unsigned int count) {
    GLenum type;
    GLboolean normalized = GL_FALSE;

    if constexpr (std::is_same_v<T, float>) {
        type = GL_FLOAT;
    }
    else if constexpr (std::is_same_v<T, unsigned int>) {
        type = GL_UNSIGNED_INT;
    }
    else if constexpr (std::is_same_v<T, unsigned char>) {
        type = GL_UNSIGNED_BYTE;
        normalized = GL_TRUE;
    }
    else {
        throw std::runtime_error("Unsupported vertex buffer type");
    }

    m_Elements.push_back({ type, count, normalized });
    m_Stride += count * VertexBufferElement::GetSizeOfType(type);
}

inline const std::vector<VertexBufferElement> GetElements() const {
    return m_Elements;
}

inline unsigned int GetStride() const {
    return m_Stride;
}

};