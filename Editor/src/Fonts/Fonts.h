#pragma once
struct ImFont;

class Fonts
{
public:
	static void LoadFonts(float fontSize = 16.0f);

	static ImFont* s_DroidSans;
	static ImFont* s_Consolas;
	static ImFont* s_Icons;
	static ImFont* s_MDIcons;
};