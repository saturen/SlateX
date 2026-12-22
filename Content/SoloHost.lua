-- Solo host script — lives in Workshop Content, ships with da Workshop.
-- Studio reads dis at Play time, substitutes __SOLO_PLACE__ (temp place
-- path) and __SOLO_RIG__ (Workshop Content rig), writes da result to
-- %TEMP%/SlateXSolo/solo_host.lua and hands it to da headless server.
-- Same logic as production Host.php, just file-loaded instead of web-served.
-- Edit freely — no rebuild needed, next Play picks it up.

local porno = __JoinPort__

LoadPlace("__SOLO_PLACE__")
local Template = LoadModel("__SOLO_RIG__", game.ServerStorage)

local NetService = game:GetService("NetworkService")
Conn = NetService:Host(porno)
print(tostring(Conn))
NetService.ErrorOccured:SetConnection(function(Err)
    print(tostring(Err))
    Shutdown()
end)

local Players = game:GetService("Players")
Players.PlayerAdded:SetConnection(function(Player)
    print("Player joined: " .. Player.Name)

    local Char = Template:Clone()
    Char.Parent = workspace
    Char.Name = Player.Name
    Char.PrimaryPart = Char:FindFirstChild("HumanoidRootPart")

    Char.Humanoid.RootPart = Char.PrimaryPart

    for _, Part in pairs(Char:GetDescendants()) do
        if Part:IsA("BasePart") then
            Part:SetNetworkOwner(Player)
            Part.Anchored = false
        end
    end


    Player.Character = Char
end)


print("da fuck?")
for _, v in pairs(game:GetDescendants()) do
    print(v:GetFullName())
end


spawn(function()
    while true do  
        local Players = game:GetService("Players")
        for _, Player in pairs(Players:GetPlayers()) do
            print(Player.Character)
        end
    end
end)