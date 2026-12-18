-- hdmi_standalone.vhd
-- Ticket 02 (TP4) : Validation autonome de la sortie HDMI 720p60 sur DE10-Nano.
--
-- Instancie :
--   1. adv7513_config (I2C @ 50 MHz) pour initialiser le transmetteur ADV7513
--   2. hdmi_generator (720p60 VIC 4 @ 74,25 MHz, PIXEL_LATENCY = 1)
--   3. Une mire RGB enregistrée (1 cycle de latence aligné sur PIXEL_LATENCY = 1)
--      avec bordure blanche (vérification du cadrage 1280x720) et 8 barres couleur.
--
-- Prérequis Quartus :
--   - Générer une Altera PLL (50 MHz -> 74,25 MHz) et connecter clk_74m25 / pll_locked.
--   - Ajouter adv7513_config.vhd, i2c_write3.vhd, hdmi_generator.vhd et ce fichier.

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity hdmi_standalone is
    port (
        -- Horloges et reset
        clk_50       : in    std_logic;  -- FPGA_CLK1_50 (50 MHz)
        clk_74m25    : in    std_logic;  -- Sortie outclk_0 de la PLL (74,25 MHz)
        pll_locked   : in    std_logic;  -- Sortie locked de la PLL
        reset_n      : in    std_logic;  -- Ex. KEY(0) (actif bas)

        -- Interface I2C ADV7513
        hdmi_tx_int  : in    std_logic;  -- HDMI_TX_INT (actif bas)
        i2c_scl      : inout std_logic;  -- HDMI_I2C_SCL
        i2c_sda      : inout std_logic;  -- HDMI_I2C_SDA

        -- Sortie vidéo HDMI (vers ADV7513)
        hdmi_tx_clk  : out   std_logic;
        hdmi_tx_de   : out   std_logic;
        hdmi_tx_hs   : out   std_logic;
        hdmi_tx_vs   : out   std_logic;
        hdmi_tx_d    : out   std_logic_vector(23 downto 0);

        -- LEDs de diagnostic
        o_i2c_ready  : out   std_logic;
        o_pll_locked : out   std_logic
    );
end entity;

architecture rtl of hdmi_standalone is

    constant H_ACTIVE : positive := 1280;
    constant V_ACTIVE : positive := 720;

    signal gen_reset_n : std_logic;
    signal x           : natural range 0 to H_ACTIVE - 1;
    signal y           : natural range 0 to V_ACTIVE - 1;
    signal active      : std_logic;

begin

    gen_reset_n  <= reset_n and pll_locked;
    hdmi_tx_clk  <= clk_74m25;
    o_pll_locked <= pll_locked;

    -- 1. Configuration I2C de l'ADV7513 (720p60 -> VIC = 4)
    u_adv7513 : entity work.adv7513_config
        generic map (
            CLK_FREQ => 50_000_000,
            I2C_FREQ => 100_000,
            VIC      => 4
        )
        port map (
            clk         => clk_50,
            reset_n     => reset_n,
            hdmi_tx_int => hdmi_tx_int,
            ready       => o_i2c_ready,
            i2c_scl     => i2c_scl,
            i2c_sda     => i2c_sda
        );

    -- 2. Générateur de timings vidéo 720p60 (PIXEL_LATENCY = 1)
    u_hdmi_gen : entity work.hdmi_generator
        generic map (
            H_ACTIVE      => H_ACTIVE,
            H_FP          => 110,
            H_SYNC        => 40,
            H_BP          => 220,
            V_ACTIVE      => V_ACTIVE,
            V_FP          => 5,
            V_SYNC        => 5,
            V_BP          => 20,
            HS_POL        => '1',
            VS_POL        => '1',
            PIXEL_LATENCY => 1
        )
        port map (
            clk         => clk_74m25,
            reset_n     => gen_reset_n,
            o_x         => x,
            o_y         => y,
            o_active    => active,
            o_new_frame => open,
            o_hs        => hdmi_tx_hs,
            o_vs        => hdmi_tx_vs,
            o_de        => hdmi_tx_de
        );

    -- 3. Mire RGB (1 cycle de registre pour correspondre à PIXEL_LATENCY = 1)
    p_mire : process (clk_74m25, gen_reset_n)
        variable bar : natural range 0 to 7;
    begin
        if gen_reset_n = '0' then
            hdmi_tx_d <= (others => '0');
        elsif rising_edge(clk_74m25) then
            if active = '0' then
                hdmi_tx_d <= x"000000";
            elsif x < 2 or x >= H_ACTIVE - 2 or y < 2 or y >= V_ACTIVE - 2 then
                -- Bordure blanche de 2 pixels pour contrôler le cadrage 1280x720
                hdmi_tx_d <= x"FFFFFF";
            else
                -- 8 barres verticales de 160 px (1280 / 8 = 160)
                bar := x / 160;
                case bar is
                    when 0 => hdmi_tx_d <= x"FFFFFF"; -- Blanc
                    when 1 => hdmi_tx_d <= x"FFFF00"; -- Jaune
                    when 2 => hdmi_tx_d <= x"00FFFF"; -- Cyan
                    when 3 => hdmi_tx_d <= x"00FF00"; -- Vert
                    when 4 => hdmi_tx_d <= x"FF00FF"; -- Magenta
                    when 5 => hdmi_tx_d <= x"FF0000"; -- Rouge
                    when 6 => hdmi_tx_d <= x"0000FF"; -- Bleu
                    when 7 => hdmi_tx_d <= x"202020"; -- Gris foncé
                end case;
            end if;
        end if;
    end process;

end architecture;
