#pragma once

namespace game
{

void ExecuteAgentCommand(std::string_view command, const nlohmann::json& rParameters, nlohmann::json& rResult);

} // namespace game
