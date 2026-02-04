#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "Vendor/window.h"
#include "Renderer.h"
#include <vector>
#include <iostream>
#include "imgui/imgui.h"
#include "imgui/imgui_impl_glfw.h"
#include "imgui/imgui_impl_opengl3.h"
#include "engine/NetworkManager.h"
#include <thread>

void RunServer() {
    if (!NetworkManager::Get().CreateHost(7777)) {
        std::cerr << "Failed to create server!" << std::endl;
        return;
    }
    while (true) {
        NetworkManager::Get().Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

int main(void) {
    std::cout << "=== Hearth and Harvest ===" << std::endl;
    std::cout << "Select mode:" << std::endl;
    std::cout << "1. Server (headless)" << std::endl;
    std::cout << "2. Client (with rendering)" << std::endl;
    std::cout << "3. Singleplayer" << std::endl;
    std::cout << "Enter choice: ";
    
    int choice;
    std::cin >> choice;
    
    NetworkManager::Get().Init();
    
    if (choice == 1) {
        std::cout << "Starting server on port 7777..." << std::endl;
        if (!NetworkManager::Get().CreateHost(7777)) {
            std::cerr << "Failed to create server!" << std::endl;
            return -1;
        }
        std::cout << "Server running. Press Ctrl+C to stop." << std::endl;
        while (true) {
            NetworkManager::Get().Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    
    std::string serverIP;
    std::thread serverThread;
    
    if (choice == 3) {
        serverThread = std::thread(RunServer);
        serverThread.detach();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        serverIP = "127.0.0.1";
    } else {
        std::cout << "Enter server IP (or 127.0.0.1 for localhost): ";
        std::cin >> serverIP;
    }
        
        Window window(1280, 720, "Hearth and Harvest");

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        ImGui::StyleColorsDark();
        
        ImGui_ImplGlfw_InitForOpenGL(window.GetWindow(), true);
        ImGui_ImplOpenGL3_Init("#version 130");

        float deltaTime = 0.0f;
        float lastFrame = 0.0f;
        Renderer renderer;
        renderer.Init();
        
        // Connect to server
        std::cout << "Connecting to server at " << serverIP << ":7777..." << std::endl;
        if (!NetworkManager::Get().Connect(serverIP, 7777)) {
            std::cerr << "Failed to connect to server!" << std::endl;
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext();
            glfwTerminate();
            return -1;
        }
        
        std::cout << "Connected! Waiting for game sync..." << std::endl;

        while (!window.shouldClose()) {
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            window.calculateDeltaTime(deltaTime, lastFrame);

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();

            renderer.processKeyboardInput(window.GetWindow(), deltaTime);
            renderer.ProcessMouseInput(window.GetWindow(), deltaTime);
            renderer.Render();

            renderer.RenderDebugUI(deltaTime);
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            glfwSwapBuffers(window.GetWindow());
            glfwPollEvents();
        }

        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();

    NetworkManager::Get().Shutdown();
    glfwTerminate();
    return 0;
}