-- Solo join script — Studio runs dis directly from Content after
-- swapping to a fresh client DataModel. Same logic as production
-- Join.php, plus a bounded Connect retry loop (da headless server
-- child needs a moment to boot). Edit freely — no rebuild needed.

local Port    = __JoinPort__
local Address = __JoinAddress__

local NetService = game:GetService("NetworkService")

local Conn = false
for i = 1, 25 do
    Conn = NetService:Connect(Address, Port)
    if Conn then break end
    print("solo: server not up yet, retry " .. i)
    wait(0.2)
end
if not Conn then
    print("solo: server never came up, giving up")
    return
end
print("connecting!")
NetService.ErrorOccured:SetConnection(function(Err)
    print(tostring(Err))
end)

game.Workspace.CurrentCamera.CameraType = Enum.CameraType.FreeCam
game.PhysicsService:Run()

-- ===== character control =====

local Workspace = game.Workspace
local Players = game.Players

-- LocalPlayer only exists after the server's LocalPlayer packet,
-- not at connect time, so wait for it
local LocalPlayer = Players.LocalPlayer
while not LocalPlayer do
    wait(0.1)
    print("waiting for LocalPlayer...")
    LocalPlayer = Players.LocalPlayer
end

spawn(function()
    while true do
        print("ya pidoras!!!")
        if LocalPlayer.Character then
            local Subject = LocalPlayer.Character:WaitForChild("Torso", 15)
            local Camera = game.Workspace.CurrentCamera
            Camera.CameraSubject = Subject
            Camera.CameraType = Enum.CameraType.Custom
            print('got char!!!')
            break
        end
        wait(1)
    end
end)
