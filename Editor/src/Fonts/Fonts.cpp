#include "Fonts.h"

#include "imgui/imgui.h"

#include "Fonts/DroidSans.cpp"
#include "Fonts/Consolas.cpp"
#include "Fonts/fa-solid.cpp"
#include "Fonts/fa-webfont.cpp"
#include "Fonts/md-regular.cpp"
#include "Fonts/md-webfont.cpp"

#include "IconsFontAwesome6.h"
#include "IconsMaterialDesign.h"
#include "IconsMaterialDesignIcons.h"

ImFont* Fonts::s_Consolas = nullptr;
ImFont* Fonts::s_DroidSans = nullptr;
ImFont* Fonts::s_Icons = nullptr;
ImFont* Fonts::s_MDIcons = nullptr;

void Fonts::LoadFonts(float fontSize)
{
	ImGuiIO& io = ImGui::GetIO();
	s_DroidSans = io.Fonts->AddFontFromMemoryCompressedTTF(DroidSans_compressed_data, DroidSans_compressed_size, fontSize);

	static const ImWchar s_FaIconRanges[] = { (ImWchar)ICON_MIN_FA, (ImWchar)ICON_MAX_16_FA, 0 };
	static const ImWchar s_MdIconRanges[] = { (ImWchar)ICON_MIN_MD, (ImWchar)ICON_MAX_16_MD, 0 };
	// Only the Material Design icons the Editor uses, as the whole set doubles the atlas; add an icon here to use it
	static const char* const s_MdiIcons[] = {
		ICON_MDI_AXIS_ARROW, ICON_MDI_CIRCLE_OUTLINE, ICON_MDI_CROP_ROTATE, ICON_MDI_JUMP_ROPE, ICON_MDI_RESIZE,
		ICON_MDI_ROTATE_ORBIT, ICON_MDI_SPOTLIGHT_BEAM, ICON_MDI_WIDGETS };
	ImFontGlyphRangesBuilder mdiIcons;
	for (const char* icon : s_MdiIcons)
		mdiIcons.AddText(icon);
	static ImVector<ImWchar> s_MdiIconRanges;
	s_MdiIconRanges.clear();
	mdiIcons.BuildRanges(&s_MdiIconRanges);
	ImFontConfig icons_config;
	icons_config.MergeMode = true;
	icons_config.PixelSnapH = true;
	icons_config.OversampleH = icons_config.OversampleV = 1;

	icons_config.GlyphOffset.y = 1.0f;
	icons_config.SizePixels = fontSize;
	io.Fonts->AddFontFromMemoryCompressedTTF(fa_solid_compressed_data, fa_solid_compressed_size, fontSize, &icons_config, s_FaIconRanges);
	io.Fonts->AddFontFromMemoryCompressedTTF(fa_webfont_compressed_data, fa_webfont_compressed_size, fontSize, &icons_config, s_FaIconRanges);

	icons_config.GlyphOffset.y = 2.0f;
	icons_config.SizePixels = fontSize + 4.0f;
	io.Fonts->AddFontFromMemoryCompressedTTF(md_webfont_compressed_data, md_webfont_compressed_size, fontSize + 4.0f, &icons_config, s_MdiIconRanges.Data);

	//icons_config.GlyphOffset.y += 4.0f;
	//io.Fonts->AddFontFromMemoryCompressedTTF(md_regular_compressed_data, md_regular_compressed_size, fontSize + 4.0f, &icons_config, s_MdIconRanges);

	//icons_config.MergeMode = false;
	//icons_config.GlyphOffset.y = 0.0f;

	ImFontConfig icons_large_config;
	icons_large_config.MergeMode = false;
	icons_large_config.PixelSnapH = true;
	icons_large_config.OversampleH = icons_large_config.OversampleV = 1;
	icons_large_config.SizePixels = 72.0f;

	s_Icons = io.Fonts->AddFontFromMemoryCompressedTTF(fa_solid_compressed_data, fa_solid_compressed_size, 72.0f, &icons_large_config, s_FaIconRanges);
	io.Fonts->AddFontFromMemoryCompressedTTF(md_regular_compressed_data, md_regular_compressed_size, 72.0f, &icons_large_config, s_MdIconRanges);

	s_Consolas = io.Fonts->AddFontFromMemoryCompressedTTF(Consolas_compressed_data, Consolas_compressed_size, fontSize);
}