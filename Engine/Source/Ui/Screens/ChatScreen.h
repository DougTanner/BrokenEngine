#pragma once

#if defined(BT_CLIENT)

namespace engine
{

class ChatScreen
{
public:

	void Render();

private:

	float mfEditIconHoverAnimation = 0.0f;
	float mfSaveHoverAnimation = 0.0f;
	float mfCancelHoverAnimation = 0.0f;
};

} // namespace engine

#endif // BT_CLIENT
