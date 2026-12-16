local mv = require("malvado")

local function init()
    local text = mv.storage.read("highscores.txt")
    if text == nil then
        print("No score file yet.")
    elseif text ~= "Ada 1200\n" then
        print("Invalid score text; leaving it unchanged.")
        return
    else
        print("Previous score: " .. text:gsub("\n", ""))
    end

    mv.storage.write("highscores.txt", "Ada 1200\n")
    print("Saved Ada 1200.")
end

return { app_id = "org.malvado.high-scores", init = init }
