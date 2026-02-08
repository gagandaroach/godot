#ifndef STREAMLINE_MANAGER_H
#define STREAMLINE_MANAGER_H

#include "core/object/class_db.h"

class StreamlineManager : public Object {
	GDCLASS(StreamlineManager, Object);

	static StreamlineManager *singleton;

	// Cached feature availability (queried after device creation)
	bool dlss_fg_available = false;
	bool dlss_sr_available = false;
	bool reflex_available = false;
	bool pcl_available = false;
	bool features_queried = false;

	// Current state
	bool dlss_fg_enabled = false;
	int dlss_sr_mode = 0; // 0=Off
	int reflex_mode = 0; // 0=Off

	void query_feature_availability();

protected:
	static void _bind_methods();

public:
	static StreamlineManager *get_singleton() { return singleton; }

	StreamlineManager();
	~StreamlineManager();

	// --- Availability ---
	bool is_streamline_available() const;
	bool is_dlss_fg_available();
	bool is_dlss_sr_available();
	bool is_reflex_available();

	// --- DLSS Frame Generation ---
	void set_dlss_fg_enabled(bool p_enabled);
	bool get_dlss_fg_enabled() const;
	Dictionary get_dlss_fg_status();

	// --- DLSS Super Resolution ---
	void set_dlss_sr_mode(int p_mode);
	int get_dlss_sr_mode() const;
	Dictionary get_dlss_sr_optimal_settings(int p_mode);

	// --- Reflex ---
	void set_reflex_mode(int p_mode);
	int get_reflex_mode() const;
	Dictionary get_reflex_stats();
};

#endif // STREAMLINE_MANAGER_H
