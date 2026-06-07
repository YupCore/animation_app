#include "common/icon_lib.h"

#include "io/media/media_importer.h"
#include "io/media/media_probe.h"
#include "common/utilities.h"

namespace AnimationAPP
{
    std::unordered_map<std::string, std::pair<Texture, std::string>> IconLib::s_Icons;

    void IconLib::Shutdown()
    {
        UnloadAllIcons();
    }

    bool IconLib::LoadIcon(const std::string& name, const std::string& filepath)
    {
        // If already loaded and has a valid texture, we're good
        auto it = s_Icons.find(name);
        if (it != s_Icons.end() && it->second.first.isValid())
            return true;

		std::vector<uint8_t> fileData;

        if (AnimationAPP::Utilities::LoadFile(filepath.c_str(), fileData))
        {
            ImageRgba8 decoded;
            if (!read_image_rgba8(
                    fileData.data(),
                    fileData.size(),
                    filepath.c_str(),
                    &decoded) ||
                decoded.width <= 0 || decoded.height <= 0) {
                return false;
            }

            // Create entry
            auto& iconData = s_Icons[name];
            iconData.second = filepath;

            return iconData.first.create(iconData.second, decoded.width, decoded.height,
                                         decoded.pixels.data());
        }
        else
        {
			ENGINE_LOG("IconLib::LoadIcon - Failed to load icon file: %s", filepath.c_str());
            return false;
        }

    }

    bool IconLib::LoadIconFromMem(
        const std::string& name,
        unsigned char* fileData,
        int len,
        const char* sourceNameHint)
    {
        // If already loaded and has a valid texture, we're good
        auto it = s_Icons.find(name);
        if (it != s_Icons.end() && it->second.first.isValid())
            return true;

        if (!fileData || len <= 0) {
            return false;
        }

        const std::string fallbackSourceName =
            path_has_supported_image_extension(name) ? name : name + ".png";
        const char* decodeSourceName =
            (sourceNameHint && *sourceNameHint)
                ? sourceNameHint
                : fallbackSourceName.c_str();

        ImageRgba8 decoded;
        if (!read_image_rgba8(
                fileData,
                static_cast<std::size_t>(len),
                decodeSourceName,
                &decoded) ||
            decoded.width <= 0 || decoded.height <= 0) {
            return false;
        }

        // Store icon
        auto& iconData = s_Icons[name];
        iconData.second = name + std::to_string(len);

        return iconData.first.create(iconData.second, decoded.width, decoded.height,
                                     decoded.pixels.data());
    }


    void IconLib::UnloadIcon(const std::string& name)
    {
        s_Icons.erase(name);
    }

    void IconLib::UnloadAllIcons()
    {
        s_Icons.clear();
    }

    void IconLib::ReloadAllIcons()
    {
        ENGINE_LOG("Reloading all icons after context restoration...");
        for (auto& pair : s_Icons)
        {
            pair.second.first.destroy();

            std::vector<uint8_t> fileData;
            if (AnimationAPP::Utilities::LoadFile(pair.second.second.c_str(), fileData))
            {
                ImageRgba8 decoded;
                if (read_image_rgba8(
                        fileData.data(),
                        fileData.size(),
                        pair.second.second.c_str(),
                        &decoded) &&
                    decoded.width > 0 && decoded.height > 0) {
                    if (!pair.second.first.create(pair.first, decoded.width, decoded.height,
                                                  decoded.pixels.data())) {
                        ENGINE_LOG("Failed to recreate icon texture for %s", pair.first.c_str());
                    }
                }
            } else {
                 ENGINE_LOG("Skipping reload for %s (might be memory-loaded)", pair.first.c_str());
            }
        }
    }

    void IconLib::Icon(const std::string& name, const ImVec2& size)
    {
        Texture* icon = GetIcon(name);
        if (!icon || !icon->isValid())
        {
            // Render placeholder if icon not found
            ImGui::Dummy(size);
            return;
        }

        // Get cursor position for background
        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        // Draw icon texture
        drawList->AddImage((ImTextureID)(intptr_t)icon->getID(),
            pos,
            ImVec2(pos.x + size.x, pos.y + size.y),
            ImVec2(0, 0), ImVec2(1, 1),
            IM_COL32(255, 255, 255, 255));

        // Advance cursor
        ImGui::Dummy(size);
    }

    bool IconLib::IconButton(const std::string& id, const std::string& iconName,
        const ImVec2& size, const ImVec4& bgColor, float padding)
    {
        Texture* icon = GetIcon(iconName);

        ImGui::PushID(id.c_str());
        ImGui::PushStyleColor(ImGuiCol_Button, bgColor);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            ImVec4(bgColor.x * 1.2f, bgColor.y * 1.2f, bgColor.z * 1.2f, bgColor.w));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,
            ImVec4(bgColor.x * 0.8f, bgColor.y * 0.8f, bgColor.z * 0.8f, bgColor.w));

        bool clicked = false;

        if (icon && icon->isValid())
        {
            // Create button with icon
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padding, padding));

            ImVec2 iconSize = ImVec2(size.x - padding * 2, size.y - padding * 2);
            clicked = ImGui::ImageButton(id.c_str(), (ImTextureID)(intptr_t)icon->getID(),
                iconSize, ImVec2(0, 0), ImVec2(1, 1),
                ImVec4(0, 0, 0, 0), ImVec4(1, 1, 1, 1));

            ImGui::PopStyleVar();
        }
        else
        {
            // Fallback to regular button
            clicked = ImGui::Button("?", size);
        }

        ImGui::PopStyleColor(3);
        ImGui::PopID();

        return clicked;
    }

    Texture* IconLib::GetIcon(const std::string& name)
    {
        auto it = s_Icons.find(name);
        if (it != s_Icons.end())
            return &it->second.first;
        return nullptr;
    }
}
