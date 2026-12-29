// Counts the zombies left for the info on the screen, and the rules a host can change in TrapShack Settings, Zombies.
// With the settings left alone, the match plays like the original.
//
// This uses none of the game's own scripts on purpose. Asking for them here loads them before the map does, and
// some Workshop maps never finish loading when that order changes.
#namespace trapshack_zombies;

function autoexec start()
{
	SetDvar("trapshack_zombiesLeft", -1);
	SetDvar("trapshack_zombieOwnRules", 0);
	level thread run();
}

function run()
{
	level endon("end_game");

	while (!is_true(level.flag) || !is_true(level.flag["initial_blackscreen_passed"]))
		wait 0.5;

	apply_rules();
	level thread watch_players();
	count_zombies();
}

function is_true(value)
{
	return isdefined(value) && (IsArray(value) || value);
}

function apply_rules()
{
	perks = GetDvarInt("trapshack_zombiePerkLimit");
	points = GetDvarInt("trapshack_zombieExtraPoints");

	// Set this late, as many maps set their own limit while they load
	if (perks > 0)
		level.perk_purchase_limit = perks;
	if (points > 0)
	{
		foreach (player in GetPlayers())
		{
			player.score += points;
			player.pers["score"] = player.score;
		}
	}
	if (perks > 0 || points > 0)
		SetDvar("trapshack_zombieOwnRules", 1);
}

function count_zombies()
{
	shown = -1;
	while (true)
	{
		left = 0;
		if (isdefined(level.zombie_team))
		{
			foreach (zombie in GetAITeamArray(level.zombie_team))
			{
				// Enemies that a round doesn't wait for
				if (!is_true(zombie.ignore_enemy_count))
					left++;
			}
		}
		if (isdefined(level.zombie_total) && level.zombie_total > 0)
			left += level.zombie_total;
		if (left != shown)
		{
			shown = left;
			SetDvar("trapshack_zombiesLeft", left);
		}
		wait 0.5;
	}
}

function watch_players()
{
	level endon("end_game");

	while (true)
	{
		foreach (player in GetPlayers())
		{
			if (!is_true(player.trapshack_watched))
			{
				player.trapshack_watched = true;
				player thread fill_magazines();
			}
		}
		wait 1;
	}
}

// The game only refills the spare ammo
function fill_magazines()
{
	self endon("disconnect");

	while (true)
	{
		self waittill("zmb_max_ammo");
		if (!GetDvarInt("trapshack_zombieMaxAmmoClip"))
			continue;
		wait 0.05;
		foreach (weapon in self GetWeaponsListPrimaries())
		{
			self SetWeaponAmmoClip(weapon, weapon.clipSize);
			if (isdefined(weapon.dualWieldWeapon) && weapon.dualWieldWeapon != level.weaponNone)
				self SetWeaponAmmoClip(weapon.dualWieldWeapon, weapon.dualWieldWeapon.clipSize);
		}
	}
}
