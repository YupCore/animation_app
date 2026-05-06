#pragma once
#include <imgui.h>
#include <string>
#include <unordered_map>
#include <memory>
#include "rendering/gl/texture.h"

namespace AnimationAPP
{
    class IconLib
    {
    public:
        // Initialize/cleanup
        static void Shutdown();

        // Icon loading
        static bool LoadIcon(const std::string& name, const std::string& filepath);
        static bool LoadIconFromMem(const std::string& name, unsigned char* data, int len);
        static void UnloadIcon(const std::string& name);
        static void UnloadAllIcons();
        static void ReloadAllIcons(); // Call this when GL context is restored

        // Icon rendering
        static void Icon(const std::string& name, const ImVec2& size);

        // Icon button (returns true when clicked)
        static bool IconButton(const std::string& id, const std::string& iconName,
            const ImVec2& size,
            const ImVec4& bgColor = ImVec4(0.3f, 0.3f, 0.3f, 1.0f),
            float padding = 3.0f);

        // Get icon texture (for custom rendering)
        static Texture2D* GetIcon(const std::string& name);

    private:
		// First is the icon name, second is pair of Texture2D and original filepath
        static std::unordered_map<std::string, std::pair<Texture2D, std::string>> s_Icons;
    };
}