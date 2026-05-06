#include "rendering/renderer.h"
#include "rendering/gl/gl_resource.h"
#include "SDL3/SDL.h"
#include <iostream>
#include <algorithm>
#include <string>
#include <glm.hpp>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>
#include <imgui_internal.h>
#include "utils/icon_lib.h"
#include "generated/fonts.h"
#include "generated/images.h"
#include "utils/utilities.h"
#include <cstring>
#include <vector>

namespace AnimationAPP
{
    // Helper to get UI scaling factor (1.0 for Desktop, higher for Mobile)
	// TODO: Should make use of DPI from SDL3 later
    static float GetUIScale()
    {
#if defined(PLATFORM_ANDROID)
        return 2.5f; // Scale up UI elements ~2.5x for touch inputs
#else
        return 1.0f;
#endif
    }

    Renderer::Renderer() : glContext(nullptr), window(nullptr) {}

    Renderer::~Renderer()
    {
        shutdown();
    }

    bool Renderer::initialize(SDL_Window* win)
    {
        window = win;

        // Set OpenGL attributes before creating context
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, GL_CONTEXT_PROFILE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, GL_MAJOR_VERSION);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, GL_MINOR_VERSION);

        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

        // Create OpenGL context
        glContext = SDL_GL_CreateContext(window);
        if (!glContext) {
            SDL_Log("Failed to create OpenGL context: %s", SDL_GetError());
            return false;
        }

        // Initialize GL function loading (desktop only)
        if (!initializeGLFunctions()) {
            SDL_Log("Failed to initialize OpenGL functions");
            return false;
        }

        // Initialize ImGui
        recreateImGuiResources();

        // Enable VSync
        SDL_GL_SetSwapInterval(-1);

        // Print OpenGL info
        SDL_Log("OpenGL Version: %s", glGetString(GL_VERSION));
        SDL_Log("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
        SDL_Log("Renderer: %s", glGetString(GL_RENDERER));

        // Set initial viewport
        int width, height;
        SDL_GetWindowSize(window, &width, &height);
        setViewport(0, 0, width, height);

        checkGLError("Renderer initialization");

        IconLib::LoadIconFromMem("AAIcon", Resources::appIconPNG, sizeof(Resources::appIconPNG));

        // Initialize canvas
        m_canvas = std::make_unique<Canvas>();
        if (!m_canvas->initialize(1920, 1080)) {
            SDL_Log("Failed to initialize canvas");
            return false;
        }

        return true;
    }

    bool Renderer::initializeGLFunctions()
    {
#ifdef USING_DESKTOP_GL
        // Load OpenGL functions with GLAD
        if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
            SDL_Log("Failed to initialize GLAD");
            return false;
        }
        SDL_Log("GLAD initialized successfully");
        return true;
#else
        // Mobile platforms have static OpenGL linking
        return true;
#endif
    }

    void Renderer::shutdown()
    {
        if (glContext) {
            // Shutdown canvas
            if (m_canvas) {
                m_canvas->shutdown();
                m_canvas.reset();
            }

            // Shutdown ImGui backends in reverse order of initialization
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext();

            IconLib::Shutdown();
            // Destroy GL context only once (window/SDL cleanup is done in main)
            SDL_GL_DestroyContext(glContext);
            glContext = nullptr;
        }
    }

    // Refactored Color Swatches to be flexible and scale-aware
	// TODO: move this to a UI helper file later, also holy shit this function is a dumpster fire
    // TODO: maybe invent ways to make Desktop/Android UI without so much manual tinkering every time?
    void DrawColorSwatches(ImVec4& colorPrimary, ImVec4& colorSecondary)
    {
        float scale = GetUIScale();

        // Configuration - scaled for platform
        const float square_sz = 30.0f * scale;
        const float offset = 30.0f * scale;
        const float label_padding = 5.0f * scale;
        const float button_spacing = 5.0f * scale;
        
        // For Android, use a smaller font scale for labels to prevent overflow
#if defined(PLATFORM_ANDROID)
        const float labelFontScale = 0.75f;
#else
        const float labelFontScale = 1.0f;
#endif

        ImGui::SetWindowFontScale(labelFontScale);
        float label_w = ImGui::CalcTextSize("Primary").x + label_padding;
        float secondary_label_w = ImGui::CalcTextSize("Secondary").x;
        ImGui::SetWindowFontScale(1.0f);

        ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[1]); // Push font to measure button accurately
#if defined(PLATFORM_ANDROID)
        ImGui::SetWindowFontScale(0.5f); // Smaller swap button on Android
#endif
        float swap_btn_w = ImGui::CalcTextSize("'").x + (ImGui::GetStyle().FramePadding.x * 2.0f);
#if defined(PLATFORM_ANDROID)
        ImGui::SetWindowFontScale(1.0f);
#endif
        ImGui::PopFont();

        float right_side_w = std::max(offset + square_sz, square_sz + button_spacing + swap_btn_w);
        float total_width = label_w + right_side_w;
        float avail_width = ImGui::GetContentRegionAvail().x;
        float center_offset_x = (avail_width - total_width) * 0.5f;

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + center_offset_x + label_w);

        ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* draw_list = ImGui::GetWindowDrawList();

        ImGui::SetCursorScreenPos(ImVec2(p.x + offset, p.y + offset));

        // Secondary Label - draw with scaled font
        ImGui::SetWindowFontScale(labelFontScale);
        float textHeight = ImGui::GetTextLineHeight();
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
            ImVec2(p.x - secondary_label_w - label_padding + offset, p.y + offset + (square_sz / 2) - (textHeight / 2)),
            ImGui::GetColorU32(ImGuiCol_Text), "Secondary");
        ImGui::SetWindowFontScale(1.0f);

        if (ImGui::ColorButton("##Secondary", colorSecondary, ImGuiColorEditFlags_NoTooltip, ImVec2(square_sz, square_sz)))
        {
            ImGui::OpenPopup("picker_secondary");
        }

        ImGui::SetCursorScreenPos(p);

        // Primary Label - draw with scaled font
        ImGui::SetWindowFontScale(labelFontScale);
        textHeight = ImGui::GetTextLineHeight();
        draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
            ImVec2(p.x - ImGui::CalcTextSize("Primary").x - label_padding, p.y + (square_sz / 2) - (textHeight / 2)),
            ImGui::GetColorU32(ImGuiCol_Text), "Primary");
        ImGui::SetWindowFontScale(1.0f);

        // Primary Button
        if (ImGui::ColorButton("##Primary", colorPrimary, ImGuiColorEditFlags_NoTooltip, ImVec2(square_sz, square_sz)))
        {
            ImGui::OpenPopup("picker_primary");
        }

        // Draw the Swap Button - smaller on Android
        ImGui::SetCursorScreenPos(ImVec2(p.x + square_sz + button_spacing - 3, p.y));

        ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[1]); // Use icon font
#if defined(PLATFORM_ANDROID)
        ImGui::SetWindowFontScale(0.5f); // Smaller swap button
#endif
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        if (ImGui::Button("'"))
        {
            std::swap(colorPrimary, colorSecondary);
        }

        ImGui::PopStyleColor(1);
#if defined(PLATFORM_ANDROID)
        ImGui::SetWindowFontScale(1.0f);
#endif
        ImGui::PopFont();

        int pickerFlags = ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview
            | ImGuiColorEditFlags_AlphaPreview | ImGuiColorEditFlags_PickerHueWheel;

        // Handle the popups
        if (ImGui::BeginPopup("picker_primary"))
        {
            ImGui::ColorPicker4("##picker1", (float*)&colorPrimary, pickerFlags);
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopup("picker_secondary"))
        {
            ImGui::ColorPicker4("##picker2", (float*)&colorSecondary, pickerFlags);
            ImGui::EndPopup();
        }

        // Reset cursor for next widget, accounting for the vertical height of the whole group
        ImGui::SetCursorScreenPos(ImVec2(p.x - label_w, p.y));

        float total_height = square_sz + offset + 10.0f * scale;
        ImGui::Dummy(ImVec2(total_width, total_height));
    }

    void Renderer::render()
    {
        double dt = 0.0;

        Uint64 counter = SDL_GetPerformanceCounter();
        Uint64 freq = SDL_GetPerformanceFrequency();

        if (m_lastCounter != 0) {
            dt = (double)(counter - m_lastCounter) / (double)freq;
        }

        m_lastCounter = counter;

        std::lock_guard<std::mutex> lock(m_dialogMutex);
        if (!m_pendingSavePath.empty()) {
            m_canvas->saveToFile(m_pendingSavePath);
            m_pendingSavePath.clear();
        }
        if (!m_pendingLoadPath.empty()) {
            m_canvas->loadFromFile(m_pendingLoadPath);
            m_pendingLoadPath.clear();
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        // Enable docking
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        // Setup
        ImGuiWindowFlags window_flags =
            ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar
            | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;

        ImGui::Begin("Dockspace", nullptr, window_flags);

        // Create dockspace
        ImGuiID dockspace_id = ImGui::GetID("AAPDockspace");

        // Only build the layout on first run or after context reset
        if (m_needsLayoutReset) {
            m_needsLayoutReset = false;
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);

            // Split the dockspace into sections
            ImGuiID dock_main_id = dockspace_id;

            // Percentage-based splits - platform specific
#if defined(PLATFORM_ANDROID)
            float timelineAspect = 0.25f;  // Smaller timeline on Android
            float toolkitAspect = 0.20f;   // Larger toolkit on Android for touch
            float mediaAspect = 0.3f;
#else
            float timelineAspect = 0.4f;
            float toolkitAspect = 0.15f;
            float mediaAspect = 0.3f;
#endif

            ImGuiID dock_down = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Down, timelineAspect, nullptr, &dock_main_id);
            ImGuiID dock_left = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Left, toolkitAspect, nullptr, &dock_main_id);
            ImGuiID dock_right = ImGui::DockBuilderSplitNode(dock_main_id, ImGuiDir_Right, mediaAspect, nullptr, &dock_main_id);

            ImGui::DockBuilderDockWindow("Toolkit", dock_left);
            ImGui::DockBuilderDockWindow("Media", dock_right);
            ImGui::DockBuilderDockWindow("Timeline", dock_down);
            ImGui::DockBuilderDockWindow("Viewport", dock_main_id);

            ImGui::DockBuilderFinish(dockspace_id);
        }

        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_None);

        // Menu bar with header
        if (ImGui::BeginMenuBar()) 
        {
            float scale = GetUIScale();
            IconLib::Icon("AAIcon", ImVec2(20 * scale, 20 * scale));
            ImGui::Dummy(ImVec2(10, 0)); // Spacing

            if(ImGui::BeginMenu("File"))
            {
                if (ImGui::MenuItem("Save"))
                {
                    const SDL_DialogFileFilter filters[] = {
                        { "PNG Images", "png" },
                        { "All Files", "*" }
                    };
                    SDL_ShowSaveFileDialog(onSaveDialog, this, window, filters, 2, "drawing.png");
                }

                if (ImGui::MenuItem("Load"))
                {
                    const SDL_DialogFileFilter filters[] = {
                        { "Images", "png;jpg;jpeg;bmp;tga" },
                        { "All Files", "*" }
                    };
                    SDL_ShowOpenFileDialog(onLoadDialog, this, window, filters, 2, NULL, false);
                }

                ImGui::EndMenu();
            }

            ImGui::EndMenuBar();
        }

        ImGui::End();


        // Toolkit (Tools + Colors)
        ImGui::Begin("Toolkit");
        ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextAlign, ImVec2(0.5f, 0.5f));

        ImGui::SeparatorText("Tools");

        float scale = GetUIScale();
        int columns = 3;
        // Scale button size for mobile (e.g., 40.0f * 2.5f = 100px, or adjusted to fit column)
        float buttonBaseSize = 40.0f * scale;

        // Safe check to ensure buttons don't overflow window
        float availW = ImGui::GetContentRegionAvail().x;
        float spacing = ImGui::GetStyle().ItemSpacing.x;
        float maxBtnSize = (availW - (columns - 1) * spacing) / columns;

        // Use the smaller of the two sizes
        float finalBtnSize = (buttonBaseSize < maxBtnSize) ? buttonBaseSize : maxBtnSize;
        // Keep it square
        ImVec2 btnSizeVec(finalBtnSize, finalBtnSize);

        float tableWidth = columns * finalBtnSize + (columns - 1) * spacing;
        float offsetX = (availW - tableWidth) * 0.5f;

        if (offsetX > 0.0f)
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + offsetX);

        if (ImGui::BeginTable("ToolsGrid", columns, ImGuiTableFlags_SizingFixedFit))
        {
            ImGui::TableNextColumn();

            // Brush tool button
            ImVec4 brushToolColor = m_brushToolActive ?
                ImVec4(0.3f, 0.45f, 0.65f, 1.0f) : ImVec4(0.2f, 0.2f, 0.2f, 1.0f);

            ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[1]); // Use icon font
            ImGui::PushStyleColor(ImGuiCol_Button, brushToolColor);

            if (ImGui::Button("L##Paint", btnSizeVec))
            {
                m_brushToolActive = !m_brushToolActive;
                SDL_Log("Brush tool: %s", m_brushToolActive ? "Active" : "Inactive");
            }
            ImGui::PopStyleColor(1);

            ImGui::PopFont();

            ImGui::EndTable();
        }

        ImGui::Dummy(ImVec2(0, 10 * scale)); // Vertical spacing
        ImGui::SeparatorText("Colors");
        ImGui::PopStyleVar();

        static ImVec4 col_pri = ImVec4(0.0f, 0.0f, 0.0f, 1.0f); // Black
        static ImVec4 col_sec = ImVec4(1.0f, 1.0f, 1.0f, 1.0f); // White

        DrawColorSwatches(col_pri, col_sec);

        if (ImGui::Button("Debug Clear", ImVec2(-1, 40 * scale)))
        {
            m_canvas->clear();
        }

        ImGui::End();

        auto& brushSettings = m_canvas->getBrushSettings();
        brushSettings.color = glm::vec4(col_pri.x, col_pri.y, col_pri.z, col_pri.w);

        // Viewport Window - Display canvas
        ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        if (m_canvas && m_canvas->isValid()) {
            // Get the content region bounds more explicitly for accurate positioning
            ImVec2 contentMin = ImGui::GetCursorStartPos();
            ImVec2 contentMax = ImGui::GetContentRegionMax();
            ImVec2 viewportSize = ImVec2(contentMax.x - contentMin.x, contentMax.y - contentMin.y);

            // Calculate aspect-ratio-correct canvas display size
            float canvasAspect = (float)m_canvas->getWidth() / (float)m_canvas->getHeight();
            float viewportAspect = viewportSize.x / viewportSize.y;

            ImVec2 displaySize;
            if (viewportAspect > canvasAspect) {
                // Viewport is wider - fit to height
                displaySize.y = viewportSize.y;
                displaySize.x = displaySize.y * canvasAspect;
            }
            else {
                // Viewport is taller - fit to width
                displaySize.x = viewportSize.x;
                displaySize.y = displaySize.x / canvasAspect;
            }

            // Center the canvas in viewport - use contentMin as base offset
            ImVec2 padding;
            padding.x = contentMin.x + (viewportSize.x - displaySize.x) * 0.5f;
            padding.y = contentMin.y + (viewportSize.y - displaySize.y) * 0.5f;

            ImGui::SetCursorPos(padding);
            ImVec2 canvasPos = ImGui::GetCursorScreenPos();
            ImVec2 cursorPos = ImGui::GetCursorPos(); // Save where we started drawing

            // Display canvas texture
            ImGui::Image(
                reinterpret_cast<void*>(static_cast<intptr_t>(m_canvas->getTextureID())),
                displaySize,
                ImVec2(0.0f, 1.0f),  // Flip Y cuz opengllll
                ImVec2(1.0f, 0.0f)
            );

            // Handle mouse/pen input for drawing
            // Note: When actively drawing, we track input even if not hovering
            bool isHovering = ImGui::IsItemHovered();

            // Input down: mouse OR pen/touch
            bool inputDown = ImGui::IsMouseDown(ImGuiMouseButton_Left) || m_penDown;
            bool inputJustPressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            bool inputJustReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);

            // For pen: detect "just pressed" by checking if we weren't drawing but pen is now down
            static bool wasPenDown = false;
            bool penJustPressed = m_penDown && !wasPenDown;
            bool penJustReleased = !m_penDown && wasPenDown;
            wasPenDown = m_penDown;

            if (m_brushToolActive && (isHovering || m_isDrawing)) {
                // Get mouse position relative to canvas
                ImVec2 mousePos = ImGui::GetMousePos();
                float pressure = m_penPressure;
                float canvasX = (mousePos.x - canvasPos.x) / displaySize.x * m_canvas->getWidth();
                float canvasY = (mousePos.y - canvasPos.y) / displaySize.y * m_canvas->getHeight();

                // Check if position is within canvas bounds
                bool inBounds = canvasX >= 0 && canvasX < m_canvas->getWidth() &&
                    canvasY >= 0 && canvasY < m_canvas->getHeight();

                if (inBounds) {
                    double now = (double)SDL_GetTicks() / 1000.0;
                    StrokePoint point(glm::vec2(canvasX, canvasY), pressure, m_penTilt, now);

                    if ((inputJustPressed || penJustPressed) && isHovering && !m_isDrawing) {
                        // Begin stroke - only when clicking/touching on the canvas
                        m_canvas->beginStroke(point);
                        m_isDrawing = true;
                    }
                    else if (inputDown && m_isDrawing) {
                        // Continue stroke
                        m_canvas->continueStroke(point, dt);
                    }
                    else if (!inputDown && !m_isDrawing && isHovering) {
                        // Hovering but not drawing - track position for pre-stroke velocity
                        m_canvas->updateHoverPosition(glm::vec2(canvasX, canvasY), now);
                    }
                }
            }

            if (m_isDrawing && !inputDown) {
                m_canvas->endStroke();
                m_isDrawing = false;
            }

			// Update the canvas (process strokes, smooth path)
            m_canvas->update();
        }

        ImGui::End();

        ImVec2 mediaPos;
        ImVec2 mediaSize;

        if (ImGui::Begin("Media"))
        {
            mediaPos = ImGui::GetWindowPos();
            mediaSize = ImGui::GetWindowSize();

            ImGui::End();
        }

        if (m_brushToolActive)
        {
            float scale = GetUIScale();
            ImVec2 spawnPos = ImVec2(mediaPos.x + 10.0f, mediaPos.y + (30.0f * scale));
            ImGui::SetNextWindowPos(spawnPos, ImGuiCond_Appearing);

            // Tweak window size for better layout
            ImGui::SetNextWindowSizeConstraints(ImVec2(300 * scale, 400 * scale), ImVec2(500 * scale, 800 * scale));

            if (ImGui::Begin("Brush Studio", &m_brushToolActive, ImGuiWindowFlags_NoDocking))
            {
                auto& brushSettings = m_canvas->getBrushSettings();

                // --- Top Bar: Preset Management ---
                static char presetName[32] = "MyBrush";
                static std::vector<std::string> brushes;
                static bool fileListUpdated = false;

                if (ImGui::Button("Save")) {
                    ImGui::OpenPopup("SaveBrushPopup");
                    strncpy(presetName, brushSettings.name.c_str(), 32);
                }
                
                ImGui::SameLine();
                if (ImGui::Button("Load Preset")) {
                     ImGui::OpenPopup("LoadBrushPopup");
                     // Refresh list
                     brushes.clear();
                     std::string brushDir = Utilities::getPrefDir("brushes");
                     if (fs::exists(brushDir)) {
                         for (const auto& entry : fs::directory_iterator(brushDir)) {
                             if (entry.path().extension() == ".abp") {
                                 brushes.push_back(entry.path().filename().stem().generic_string());
                             }
                         }
                         std::sort(brushes.begin(), brushes.end());
                     }
                }

                ImGui::SameLine();
                ImGui::TextDisabled("v%s", "1.0");

                // Save Popup
                if (ImGui::BeginPopup("SaveBrushPopup")) {
                    ImGui::Text("Save Preset");
                    ImGui::InputText("Name", presetName, 32);
                    if (ImGui::Button("Save", ImVec2(-1, 0))) {
                        brushSettings.name = presetName;
                        std::string filename = Utilities::getPrefDir("/brushes/") + presetName + ".brush";
                        m_canvas->saveBrushPreset(filename);
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndPopup();
                }

                // Load Popup
                if (ImGui::BeginPopup("LoadBrushPopup")) {
                     ImGui::TextDisabled("Select a brush:");
                     if (brushes.empty()) {
                         ImGui::Text("No brushes found in brushes directory");
                     } else {
                         for (const auto& name : brushes) {
                             // Show only filename
                             if (ImGui::Selectable(name.c_str())) {
                                 m_canvas->loadBrushPreset(name);
                             }
                         }
                     }
                     ImGui::EndPopup();
                }

                ImGui::Separator();
                
                // --- Main Sliders ---
                // We use your custom parameter controls helper here
                auto drawParamControl = [&](const char* label, ParameterSettings& param, float minV, float maxV) {
                    ImGui::PushID(label);
                    
                    // Header line: Label + Source Combo
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("%s", label);
                    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 110.0f * scale);
                    
                    int src = (int)param.source;
                    const char* sources[] = { "Const", "Pressure", "Speed", "Tilt", "Random" };
                    if (ImGui::Combo("##src", &src, sources, 5, -1)) {
                        param.source = (InputSource)src;
                    }

                    // Main Value Slider
                    ImGui::SliderFloat("##base", &param.baseValue, minV, maxV, "%.3f");

                    // Dynamics sub-menu if not constant
                    //if (param.source != InputSource::Constant) {
                    //    if (ImGui::TreeNode("Dynamics")) {
                    //        ImGui::SliderFloat("Min Factor", &param.minFactor, 0.0f, 1.0f);
                    //        ImGui::SliderFloat("Response", &param.sensitivity, 0.0f, 2.0f, "%.2f");
                    //        ImGui::TreePop();
                    //    }
                    //}

                    ImGui::PopID();
                    ImGui::Spacing();
                };

                drawParamControl("Size", brushSettings.size, 1.0f, 300.0f);
                drawParamControl("Opacity", brushSettings.opacity, 0.0f, 1.0f);
                drawParamControl("Flow", brushSettings.flow, 0.0f, 1.0f);

                ImGui::Dummy(ImVec2(0, 10));

                // --- Tabs for detailed settings ---
                if (ImGui::BeginTabBar("BrushTabs"))
                {
                    // === 1. General Tab ===
                    if (ImGui::BeginTabItem("General")) {
                        ImGui::Dummy(ImVec2(0, 5));
                        
                        drawParamControl("Size", brushSettings.size, 1.0f, 500.0f);
                        drawParamControl("Opacity", brushSettings.opacity, 0.0f, 1.0f);
                        drawParamControl("Flow", brushSettings.flow, 0.0f, 1.0f);
                        
                        ImGui::Separator();
                        ImGui::Text("Blending");
                        
                        int current = static_cast<int>(brushSettings.blendMode);
                        if (ImGui::Combo("Blend Mode", &current, BlendModeNames, static_cast<int>(BlendMode::COUNT))) {
                            brushSettings.blendMode = static_cast<BlendMode>(current);
                        }

                        int accMode = static_cast<int>(brushSettings.accumulationMode);
                        const char* accModes[] = { "Normal", "Smooth Additive" };
                        if (ImGui::Combo("Accumulation", &accMode, accModes, 2)) {
                            brushSettings.accumulationMode = static_cast<AccumulationMode>(accMode);
                        }

                        ImGui::EndTabItem();
                    }

                    // === 2. Shape Tab ===
                    if (ImGui::BeginTabItem("Shape")) {
                        ImGui::Dummy(ImVec2(0, 5));
                        
                        const char* typeNames[] = { "Procedural Circle", "Bitmap Texture" };
                        int currentType = static_cast<int>(brushSettings.type);
                        if (ImGui::Combo("Type", &currentType, typeNames, 2)) {
                            brushSettings.type = static_cast<BrushType>(currentType);
                        }

                        if (brushSettings.type == BrushType::Texture) {
                            ImGui::TextDisabled("(Texture selection not implemented)");
                            // TODO: Add texture browser
                            ImGui::SliderFloat("Texture Scale", &brushSettings.textureScale, 0.1f, 5.0f);
                        }

                        ImGui::Separator();
                        ImGui::Text("Tip Geometry");

                        drawParamControl("Ratio (Roundness)", brushSettings.ratio, 0.0f, 1.0f);
                        drawParamControl("Hardness", brushSettings.hardness, 0.0f, 1.0f);
                        drawParamControl("Softness", brushSettings.softness, 0.0f, 1.0f);
                        drawParamControl("Sharpness", brushSettings.sharpness, 0.0f, 10.0f);
                        ImGui::SliderFloat("Sharpness Cutoff", &brushSettings.sharpnessThreshold, 0.0f, 100.0f);

                        ImGui::Separator();
                        ImGui::Text("Rotation");
                        
                        float angleRad = brushSettings.angle;
                        float angleDeg = glm::degrees(angleRad);
                        if (ImGui::SliderFloat("Base Angle", &angleDeg, 0.0f, 360.0f)) {
                            brushSettings.angle = glm::radians(angleDeg);
                        }

                        int rotMode = (int)brushSettings.rotationMode;
                        const char* rotModes[] = { "Fixed", "Random", "Stroke Direction" };
                        if (ImGui::Combo("Rotation Mode", &rotMode, rotModes, 3)) {
                            brushSettings.rotationMode = (RotationMode)rotMode;
                        }

                        drawParamControl("Rotation Dynamic", brushSettings.rotationAmount, 0.0f, 2.0f);

                        // Scatter (Moved from Dynamics)
                        ImGui::Separator();
                        ImGui::Text("Scatter");
                        drawParamControl("Scatter Amount", brushSettings.scatter.amount, 0.0f, 5.0f);
                        ImGui::Checkbox("X-Axis", &brushSettings.scatter.axisX);
                        ImGui::SameLine();
                        ImGui::Checkbox("Y-Axis", &brushSettings.scatter.axisY);

                        // Mirror
                        ImGui::Separator();
                        ImGui::Text("Mirror");
                        ImGui::Checkbox("Horiz. Flip", &brushSettings.mirror.horizontalEnabled);
                        ImGui::SameLine();
                        ImGui::Checkbox("Vert. Flip", &brushSettings.mirror.verticalEnabled);
                        if (brushSettings.mirror.horizontalEnabled || brushSettings.mirror.verticalEnabled) {
                            drawParamControl("Mirror Probability", brushSettings.mirror.sensor, 0.0f, 1.0f);
                        }

                        ImGui::EndTabItem();
                    }

                    // === 3. Color Tab ===
                    if (ImGui::BeginTabItem("Color")) {
                        ImGui::Dummy(ImVec2(0, 5));
                        
                        ImGui::Text("HSV Dynamics");
                        drawParamControl("Hue Shift", brushSettings.colorDynamics.hue, -1.0f, 1.0f);
                        drawParamControl("Sat Shift", brushSettings.colorDynamics.saturation, -1.0f, 1.0f);
                        drawParamControl("Val Shift", brushSettings.colorDynamics.value, -1.0f, 1.0f);

                        ImGui::Separator();
                        ImGui::Text("Color Mixing");
                        drawParamControl("Mix with Canvas", brushSettings.colorMix.mix, 0.0f, 1.0f);
                        drawParamControl("Darken", brushSettings.colorMix.darken, 0.0f, 1.0f);

                        ImGui::EndTabItem();
                    }
                    
                    // === 4. Stroke Tab ===
                    if (ImGui::BeginTabItem("Stroke")) {
                        ImGui::Dummy(ImVec2(0, 5));

                        drawParamControl("Spacing", brushSettings.spacing, 0.02f, 5.0f);
                        ImGui::SliderFloat("Smoothing", &brushSettings.smoothing, 0.0f, 0.98f);

                        ImGui::Separator();
                        ImGui::Text("Airbrush");
                        ImGui::Checkbox("Enabled", &brushSettings.airbrush.enabled);
                        if (brushSettings.airbrush.enabled) {
                            ImGui::SliderFloat("Rate", &brushSettings.airbrush.rate, 1.0f, 100.0f, "%.0f / sec");
                            ImGui::Checkbox("Ignore Spacing", &brushSettings.airbrush.ignoreSpacing);
                        }

                        // Fade settings
                        ImGui::Separator();
                        ImGui::Text("Fade Out");
                        
                        auto sliderPercent = [](const char* label, float* v, float v_min, float v_max) {
                            float percent = *v * 100.0f;
                            if (ImGui::SliderFloat(label, &percent, v_min * 100.0f, v_max * 100.0f, "%.0f%%")) *v = percent / 100.0f;
                        };

                        if (ImGui::TreeNode("Size Fade")) {
                            sliderPercent("Start", &brushSettings.sizeFade.start, 0.0f, 2.0f);
                            sliderPercent("End", &brushSettings.sizeFade.end, 0.0f, 2.0f);
                            ImGui::SliderFloat("Distance", &brushSettings.sizeFade.fadeDistance, 1.0f, 500.0f, "%.0f px");
                            ImGui::Checkbox("Force Fade End", &brushSettings.sizeFade.forceFadeOut);
                            ImGui::TreePop();
                        }

                        if (ImGui::TreeNode("Opacity Fade")) {
                            sliderPercent("Start", &brushSettings.opacityFade.start, 0.0f, 2.0f);
                            sliderPercent("End", &brushSettings.opacityFade.end, 0.0f, 2.0f);
                            ImGui::SliderFloat("Distance", &brushSettings.opacityFade.fadeDistance, 1.0f, 500.0f, "%.0f px");
                            ImGui::Checkbox("Force Fade End", &brushSettings.opacityFade.forceFadeOut);
                            ImGui::TreePop();
                        }

                        ImGui::EndTabItem();
                    }

                    // === 5. Masking Tab ===
                    if (ImGui::BeginTabItem("Masking")) {
                        ImGui::Dummy(ImVec2(0, 5));
                        
                        ImGui::Checkbox("Enable Mask", &brushSettings.maskingBrush.enabled);
                        
                        if (brushSettings.maskingBrush.enabled) {
                            ImGui::Separator();
                            
                            int maskOp = static_cast<int>(brushSettings.maskingBrush.compositeOp);
                            const char* maskOps[] = { "Multiply", "Subtract", "Intersect" };
                            if (ImGui::Combo("Mode", &maskOp, maskOps, 3)) {
                                brushSettings.maskingBrush.compositeOp = static_cast<MaskCompositeOp>(maskOp);
                            }

                            ImGui::Checkbox("Sync Size", &brushSettings.maskingBrush.useMasterSize);
                            if (brushSettings.maskingBrush.useMasterSize) {
                                ImGui::SliderFloat("Scale Factor", &brushSettings.maskingBrush.masterSizeCoeff, 0.1f, 4.0f);
                            } else {
                                drawParamControl("Size", brushSettings.maskingBrush.maskSize, 1.0f, 300.0f);
                            }
                            
                            drawParamControl("Opacity", brushSettings.maskingBrush.maskOpacity, 0.0f, 1.0f);
                            drawParamControl("Rotation", brushSettings.maskingBrush.maskRotation, 0.0f, 1.0f);
                            
                            // Mask Texture placeholder
                            ImGui::TextDisabled("Mask Texture (Not Implemented)");
                        }

                        ImGui::EndTabItem();
                    }

                    // === 6. Precision Tab ===
                    if (ImGui::BeginTabItem("Precision")) {
                        ImGui::Dummy(ImVec2(0, 5));
                        
                        ImGui::Checkbox("Weighted Smoothing", &brushSettings.precision.useWeightedSmoothing);
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Averages position over time. Better for jittery digitizers.");

                        ImGui::Checkbox("Auto Smoothing", &brushSettings.precision.autoSmoothing);
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Adapts smoothing based on speed and stroke curvature.");

                        ImGui::SliderFloat("Pressure Delta", &brushSettings.precision.maxPressureDelta, 0.01f, 1.0f);
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Limits sudden pressure jumps. Lower = smoother pressure.");

                        ImGui::SliderFloat("Anti-Aliasing", &brushSettings.precision.antiAliasing, 0.0f, 1.0f);
                        
                        ImGui::EndTabItem();
                    }

                    ImGui::EndTabBar();
                }
                
                ImGui::End();
            }
        }

        ImGui::Begin("Timeline");

        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    void Renderer::recreateImGuiResources()
    {
        // If backend already initialized, shut it down first
        if (ImGui::GetCurrentContext()) {
            if (ImGui::GetIO().BackendRendererName != nullptr) {
                ImGui_ImplOpenGL3_Shutdown();
            }
            if (ImGui::GetIO().BackendPlatformName != nullptr) {
                ImGui_ImplSDL3_Shutdown();
            }
            ImGui::DestroyContext();
        }

        ImGui::CreateContext();
        m_needsLayoutReset = true; // Flag for layout rebuild
        ImGui_ImplSDL3_InitForOpenGL(window, glContext);

#if defined(USING_GLES)
        ImGui_ImplOpenGL3_Init("#version 300 es");
#else
        ImGui_ImplOpenGL3_Init("#version 330");
#endif

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr; // Don't save imgui.ini
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_DockingEnable;
        io.ConfigDpiScaleFonts = true;     // Important: This handles font scaling based on DPI
        io.ConfigDpiScaleViewports = true;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
        io.MouseDrawCursor = false;
        io.ConfigWindowsResizeFromEdges = true;

        // Load Font
        io.Fonts->Clear();

        float fontSize = 14.0f;

        ImFontConfig fontConfig;
        fontConfig.FontDataOwnedByAtlas = false;
        io.Fonts->AddFontFromMemoryTTF(
            reinterpret_cast<void*>(Resources::ttfGilroy), sizeof(Resources::ttfGilroy),
            fontSize, &fontConfig
        );
        g_fontIcons = io.Fonts->AddFontFromMemoryTTF(
            reinterpret_cast<void*>(Resources::ttfIcons), sizeof(Resources::ttfIcons),
            fontSize * 2, &fontConfig
        );
        io.Fonts->Build();

        // Style Adjustments
        auto& style = ImGui::GetStyle();

        style.WindowRounding = 0.0f;
        style.WindowBorderSize = 0.0f;
        style.WindowPadding = ImVec2(0, 0);

        // Mobile specific sizing
#if defined(PLATFORM_ANDROID)
        // Drastically increase touch targets without increasing font size
        style.GrabMinSize = 40.0f;      // Larger scroll/slider grabber
        style.ScrollbarSize = 35.0f;    // Thicker scrollbars
        style.FramePadding = ImVec2(12, 10);
        style.ItemSpacing = ImVec2(12, 12);
        style.ItemInnerSpacing = ImVec2(10, 10);
        style.TouchExtraPadding = ImVec2(5.0f, 5.0f); // Make inputs forgive inaccurate touches
        style.WindowBorderSize = 0.0f; // Clean look

        // Center text in window titles for better mobile look
        style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
#endif

        ImGui::StyleColorsDark();
        auto* colors = style.Colors;
        colors[ImGuiCol_WindowBg] = ImVec4(0.08f, 0.08f, 0.09f, 0.94f);
        colors[ImGuiCol_Header] = ImVec4(0.20f, 0.25f, 0.35f, 0.80f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.35f, 0.50f, 0.80f);
        colors[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.45f, 0.65f, 1.00f);
        colors[ImGuiCol_Button] = ImVec4(0.15f, 0.15f, 0.18f, 1.00f);
        colors[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.24f, 0.28f, 1.00f);
        colors[ImGuiCol_ButtonActive] = ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
    }

    void Renderer::onContextLost()
    {
        SDL_Log("App entering background - Backing up canvas...");
        if (m_canvas) {
            m_canvas->backup();
        }

        SDL_Log("OpenGL Context Lost - Cleaning up resources");

        // Notify the resource manager that context is lost
        GLResourceManager::instance().onContextLost();

        if (ImGui::GetCurrentContext()) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext();
        }

        if (glContext) {
            glContext = nullptr;
        }
    }

    void Renderer::onContextRestored()
    {
        SDL_Log("OpenGL Context Restored - Re-initializing");

        // 1. Create new context
        glContext = SDL_GL_CreateContext(window);
        if (!glContext) {
            SDL_Log("Failed to recreate OpenGL context: %s", SDL_GetError());
            return;
        }

        // 2. Reload GL functions (primarily for desktop if context was somehow lost)
        initializeGLFunctions();

        // 3. Recreate ImGui
        recreateImGuiResources();

        // 4. Reload Icons
        IconLib::ReloadAllIcons();

        // 5. Set up post-recreation callback for Canvas (runs after GLResourceManager recreates resources)
        GLResourceManager::instance().setPostRecreateCallback([this]() {
            if (m_canvas) {
                m_canvas->onResourcesRecreated();
            }
        });

        // 6. Let GLResourceManager recreate all registered resources
        GLResourceManager::instance().onContextRestored();

        // Set initial viewport
        int width, height;
        SDL_GetWindowSize(window, &width, &height);
        setViewport(0, 0, width, height);

        SDL_Log("Context restoration complete");
    }

    void Renderer::setClearColor(float r, float g, float b, float a)
    {
        glClearColor(r, g, b, a);
    }

    void Renderer::clear()
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void Renderer::setViewport(int x, int y, int width, int height)
    {
        glViewport(x, y, width, height);
    }

    void Renderer::handlePenEvent(const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_PEN_DOWN:
            m_penDown = true;
            break;
        case SDL_EVENT_PEN_UP:
            m_penDown = false;
            m_penPressure = 1.0f;
            break;
        case SDL_EVENT_PEN_AXIS:
            // Pen events are usually high frequency and accurate, no smoothing needed/wanted usually?
            // But let's verify if user wants smoothing on Pen too. User said "touch only".
            if (event.paxis.axis == SDL_PEN_AXIS_PRESSURE) {
                m_penPressure = event.paxis.value;
                if (m_penPressure <= 0.0f) m_penPressure = 1.0f;
                // Clamp to 1.0 max
                if (m_penPressure > 1.0f) m_penPressure = 1.0f;
            } else if (event.paxis.axis == SDL_PEN_AXIS_XTILT) {
                m_penTilt.x = event.paxis.value;
            } else if (event.paxis.axis == SDL_PEN_AXIS_YTILT) {
                m_penTilt.y = event.paxis.value;
            }
            break;
        case SDL_EVENT_FINGER_DOWN:
            m_penDown = true;
            m_smoothPressure = event.tfinger.pressure; // Reset smoothing on down
            if (m_smoothPressure <= 0.0f) m_smoothPressure = 1.0f;
            
            m_penPressure = m_smoothPressure;
            break;
        case SDL_EVENT_FINGER_MOTION:
            {
                float targetPressure = event.tfinger.pressure;
                if (targetPressure <= 0.0f) targetPressure = 1.0f;
                
                // EMA Smoothing for Touch
                // Factor 0.3 means 30% new, 70% old -> fairly heavy smoothing for stability
                m_smoothPressure = glm::mix(m_smoothPressure, targetPressure, 0.3f);
                
                m_penPressure = m_smoothPressure;
            }
            break;
        case SDL_EVENT_FINGER_UP:
            m_penDown = false;
            m_penPressure = 1.0f;
            break;
        default:
            break;
        }
    }

    void SDLCALL Renderer::onSaveDialog(void* userdata, const char* const* filelist, int filter)
    {
        if (!filelist || !filelist[0]) return;
        Renderer* renderer = static_cast<Renderer*>(userdata);
        
        std::lock_guard<std::mutex> lock(renderer->m_dialogMutex);
        renderer->m_pendingSavePath = filelist[0];
    }

    void SDLCALL Renderer::onLoadDialog(void* userdata, const char* const* filelist, int filter)
    {
        if (!filelist || !filelist[0]) return;
        Renderer* renderer = static_cast<Renderer*>(userdata);

        std::lock_guard<std::mutex> lock(renderer->m_dialogMutex);
        renderer->m_pendingLoadPath = filelist[0];
    }
}

void checkGLError(const char* operation)
{
    GLenum error;
    while ((error = glGetError()) != GL_NO_ERROR) {
        SDL_Log("OpenGL Error after %s: 0x%x", operation, error);
    }
}
