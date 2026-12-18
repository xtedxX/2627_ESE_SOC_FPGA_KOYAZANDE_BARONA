-- sprites_avalon.vhd
-- IP Avalon-MM de gestion de 64 sprites rectangulaires avec double banque (CDC),
-- interruption VSync, lecture des boutons poussoirs et pilotage des 10 LEDs TELECRAN.
--
-- Espace d'adressage Avalon-MM : 2 Ko (512 mots de 32 bits, avs_address 8 downto 0)
--   0x000..0x3FF : 64 sprites x 4 mots (16 octets par sprite)
--     +0x00 : [15:0] = x (uint16), [31:16] = y (uint16)
--     +0x04 : [15:0] = width (uint16), [31:16] = height (uint16)
--     +0x08 : [23:0] = couleur RGB 24 bits ([23:16]=R, [15:8]=G, [7:0]=B)
--     +0x0C : réservé (lecture 0)
--   0x400 : REG_COMMIT   (W: bit 0 = 1 -> bascule banque d'écriture -> affichage au prochain VSync ; R: bit 0 = pending)
--   0x404 : REG_IRQ_ACK  (W: bit 0 = 1 -> acquitte l'IRQ ; R: bit 0 = irq_pending)
--   0x408 : REG_IRQ_MASK (R/W: bit 0 = 1 -> autorise l'IRQ)
--   0x40C : REG_BUTTONS  (R: bit 0 = LEFT_PB, bit 1 = RIGHT_PB, synchronisés)
--   0x410 : REG_LEDS     (R/W: bits [9:0] -> LED0..LED9)
--
-- Domaines d'horloge :
--   - clk_50    : horloge bus Avalon-MM (50 MHz)
--   - clk_74m25 : horloge pixel HDMI (74,25 MHz), latence RGB = 1 cycle (PIXEL_LATENCY = 1)

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity sprites_avalon is
    generic (
        NUM_SPRITES : positive := 64
    );
    port (
        -- Domaine Avalon-MM (50 MHz)
        clk             : in  std_logic;
        reset_n         : in  std_logic;
        avs_address     : in  std_logic_vector(8 downto 0);
        avs_read        : in  std_logic;
        avs_readdata    : out std_logic_vector(31 downto 0);
        avs_write       : in  std_logic;
        avs_writedata   : in  std_logic_vector(31 downto 0);

        -- Interruption vers HPS (niveau actif haut)
        irq             : out std_logic;

        -- Conduit vidéo (domaine pixel 74,25 MHz)
        clk_pixel       : in  std_logic;
        reset_pixel_n   : in  std_logic;
        i_x             : in  std_logic_vector(10 downto 0); -- 0..1279
        i_y             : in  std_logic_vector(9 downto 0);  -- 0..719
        i_active        : in  std_logic;
        i_new_frame     : in  std_logic;
        o_rgb           : out std_logic_vector(23 downto 0);

        -- Conduit TELECRAN (boutons poussoirs et LEDs)
        i_btn_left      : in  std_logic;
        i_btn_right     : in  std_logic;
        o_leds          : out std_logic_vector(9 downto 0)
    );
end entity;

architecture rtl of sprites_avalon is

    type sprite_t is record
        x     : unsigned(15 downto 0);
        y     : unsigned(15 downto 0);
        w     : unsigned(15 downto 0);
        h     : unsigned(15 downto 0);
        color : std_logic_vector(23 downto 0);
    end record;

    constant SPRITE_INIT : sprite_t := (
        x     => (others => '0'),
        y     => (others => '0'),
        w     => (others => '0'),
        h     => (others => '0'),
        color => (others => '0')
    );

    type sprite_array_t is array (0 to NUM_SPRITES - 1) of sprite_t;

    -- Banques de sprites : écriture (50 MHz) et affichage (74,25 MHz)
    signal wr_sprites   : sprite_array_t := (others => SPRITE_INIT);
    signal disp_sprites : sprite_array_t := (others => SPRITE_INIT);

    -- Registres de contrôle (domaine 50 MHz)
    signal irq_pending  : std_logic := '0';
    signal irq_mask     : std_logic := '0';
    signal reg_leds     : std_logic_vector(9 downto 0) := (others => '0');

    -- Synchronisation boutons (domaine 50 MHz)
    signal btn_l_s1, btn_l_s2 : std_logic := '1';
    signal btn_r_s1, btn_r_s2 : std_logic := '1';

    -- CDC COMMIT (50 MHz -> 74,25 MHz, handshake 4 phases)
    signal commit_pending_50 : std_logic := '0';
    signal commit_req_50     : std_logic := '0';
    signal commit_ack_sync1  : std_logic := '0';
    signal commit_ack_sync2  : std_logic := '0';

    signal commit_req_sync1  : std_logic := '0';
    signal commit_req_sync2  : std_logic := '0';
    signal commit_ack_74     : std_logic := '0';

    -- CDC new_frame (74,25 MHz -> 50 MHz, toggle-to-pulse)
    signal nf_toggle_74 : std_logic := '0';
    signal nf_sync1     : std_logic := '0';
    signal nf_sync2     : std_logic := '0';
    signal nf_prev      : std_logic := '0';
    signal nf_pulse_50  : std_logic;

begin

    o_leds <= reg_leds;
    irq    <= irq_pending and irq_mask;

    -- =========================================================================
    -- Domaine 50 MHz : Interface Avalon-MM, boutons, IRQ, CDC
    -- =========================================================================
    nf_pulse_50 <= nf_sync2 xor nf_prev;

    p_avalon : process (clk, reset_n)
        variable sp_idx  : integer range 0 to NUM_SPRITES - 1;
        variable reg_sel : std_logic_vector(1 downto 0);
    begin
        if reset_n = '0' then
            wr_sprites        <= (others => SPRITE_INIT);
            irq_pending       <= '0';
            irq_mask          <= '0';
            reg_leds          <= (others => '0');
            commit_pending_50 <= '0';
            commit_req_50     <= '0';
            commit_ack_sync1  <= '0';
            commit_ack_sync2  <= '0';
            nf_sync1          <= '0';
            nf_sync2          <= '0';
            nf_prev           <= '0';
            btn_l_s1          <= '1';
            btn_l_s2          <= '1';
            btn_r_s1          <= '1';
            btn_r_s2          <= '1';
        elsif rising_edge(clk) then
            -- Synchronisation des entrées asynchrones
            btn_l_s1 <= i_btn_left;
            btn_l_s2 <= btn_l_s1;
            btn_r_s1 <= i_btn_right;
            btn_r_s2 <= btn_r_s1;

            -- CDC new_frame (74,25 MHz -> 50 MHz)
            nf_sync1 <= nf_toggle_74;
            nf_sync2 <= nf_sync1;
            nf_prev  <= nf_sync2;

            -- CDC commit ack (74,25 MHz -> 50 MHz)
            commit_ack_sync1 <= commit_ack_74;
            commit_ack_sync2 <= commit_ack_sync1;

            -- Handshake COMMIT côté 50 MHz
            if commit_ack_sync2 = '1' then
                commit_req_50 <= '0';
            elsif commit_pending_50 = '1' and commit_req_50 = '0' then
                commit_req_50     <= '1';
                commit_pending_50 <= '0';
            end if;

            -- Gestion de l'IRQ (priorité à l'arrivée d'une nouvelle frame)
            if nf_pulse_50 = '1' then
                irq_pending <= '1';
            elsif avs_write = '1' and avs_address = "100000001" then -- 0x404 REG_IRQ_ACK
                if avs_writedata(0) = '1' then
                    irq_pending <= '0';
                end if;
            end if;

            -- Écritures Avalon-MM
            if avs_write = '1' then
                if avs_address(8) = '0' then
                    -- 0x000..0x3FF : 64 sprites
                    sp_idx  := to_integer(unsigned(avs_address(7 downto 2)));
                    reg_sel := avs_address(1 downto 0);
                    case reg_sel is
                        when "00" =>
                            wr_sprites(sp_idx).x <= unsigned(avs_writedata(15 downto 0));
                            wr_sprites(sp_idx).y <= unsigned(avs_writedata(31 downto 16));
                        when "01" =>
                            wr_sprites(sp_idx).w <= unsigned(avs_writedata(15 downto 0));
                            wr_sprites(sp_idx).h <= unsigned(avs_writedata(31 downto 16));
                        when "10" =>
                            wr_sprites(sp_idx).color <= avs_writedata(23 downto 0);
                        when others =>
                            null;
                    end case;
                else
                    -- 0x400.. : registres de contrôle
                    case avs_address is
                        when "100000000" => -- 0x400 REG_COMMIT
                            if avs_writedata(0) = '1' then
                                commit_pending_50 <= '1';
                            end if;
                        when "100000010" => -- 0x408 REG_IRQ_MASK
                            irq_mask <= avs_writedata(0);
                        when "100000100" => -- 0x410 REG_LEDS
                            reg_leds <= avs_writedata(9 downto 0);
                        when others =>
                            null;
                    end case;
                end if;
            end if;
        end if;
    end process;

    -- Lecture combinatoire Avalon-MM (readLatency = 0)
    p_avalon_read : process (avs_read, avs_address, wr_sprites,
                             commit_pending_50, commit_req_50,
                             irq_pending, irq_mask,
                             btn_l_s2, btn_r_s2, reg_leds)
        variable sp_idx  : integer range 0 to NUM_SPRITES - 1;
        variable reg_sel : std_logic_vector(1 downto 0);
    begin
        avs_readdata <= (others => '0');
        if avs_read = '1' then
            if avs_address(8) = '0' then
                sp_idx  := to_integer(unsigned(avs_address(7 downto 2)));
                reg_sel := avs_address(1 downto 0);
                case reg_sel is
                    when "00" =>
                        avs_readdata <= std_logic_vector(wr_sprites(sp_idx).y) &
                                        std_logic_vector(wr_sprites(sp_idx).x);
                    when "01" =>
                        avs_readdata <= std_logic_vector(wr_sprites(sp_idx).h) &
                                        std_logic_vector(wr_sprites(sp_idx).w);
                    when "10" =>
                        avs_readdata <= x"00" & wr_sprites(sp_idx).color;
                    when others =>
                        avs_readdata <= (others => '0');
                end case;
            else
                case avs_address is
                    when "100000000" => -- 0x400 REG_COMMIT
                        avs_readdata(0) <= commit_pending_50 or commit_req_50;
                    when "100000001" => -- 0x404 REG_IRQ_ACK
                        avs_readdata(0) <= irq_pending;
                    when "100000010" => -- 0x408 REG_IRQ_MASK
                        avs_readdata(0) <= irq_mask;
                    when "100000011" => -- 0x40C REG_BUTTONS
                        avs_readdata(0) <= btn_l_s2;
                        avs_readdata(1) <= btn_r_s2;
                    when "100000100" => -- 0x410 REG_LEDS
                        avs_readdata(9 downto 0) <= reg_leds;
                    when others =>
                        avs_readdata <= (others => '0');
                end case;
            end if;
        end if;
    end process;

    -- =========================================================================
    -- Domaine 74,25 MHz : CDC bascule de banque + Pipeline pixel (latence = 1)
    -- =========================================================================
    p_pixel : process (clk_pixel, reset_pixel_n)
        variable px         : unsigned(16 downto 0);
        variable py         : unsigned(16 downto 0);
        variable sx, sy     : unsigned(16 downto 0);
        variable sw, sh     : unsigned(16 downto 0);
        variable pixel_rgb  : std_logic_vector(23 downto 0);
    begin
        if reset_pixel_n = '0' then
            disp_sprites     <= (others => SPRITE_INIT);
            commit_req_sync1 <= '0';
            commit_req_sync2 <= '0';
            commit_ack_74    <= '0';
            nf_toggle_74     <= '0';
            o_rgb            <= (others => '0');
        elsif rising_edge(clk_pixel) then
            -- CDC commit req (50 MHz -> 74,25 MHz)
            commit_req_sync1 <= commit_req_50;
            commit_req_sync2 <= commit_req_sync1;

            if commit_req_sync2 = '0' then
                commit_ack_74 <= '0';
            elsif i_new_frame = '1' and commit_ack_74 = '0' then
                disp_sprites  <= wr_sprites;
                commit_ack_74 <= '1';
            end if;

            -- Impulsion new_frame -> bascule toggle pour domaine 50 MHz
            if i_new_frame = '1' then
                nf_toggle_74 <= not nf_toggle_74;
            end if;

            -- Calcul pixel (1 cycle de registre -> PIXEL_LATENCY = 1)
            if i_active = '0' then
                o_rgb <= x"000000";
            else
                px := resize(unsigned(i_x), 17);
                py := resize(unsigned(i_y), 17);
                pixel_rgb := x"000000";

                -- Parcours décroissant : sprite 0 prioritaire
                for i in NUM_SPRITES - 1 downto 0 loop
                    if disp_sprites(i).w /= 0 and disp_sprites(i).h /= 0 then
                        sx := resize(disp_sprites(i).x, 17);
                        sy := resize(disp_sprites(i).y, 17);
                        sw := resize(disp_sprites(i).w, 17);
                        sh := resize(disp_sprites(i).h, 17);

                        if px >= sx and px < sx + sw and
                           py >= sy and py < sy + sh then
                            pixel_rgb := disp_sprites(i).color;
                        end if;
                    end if;
                end loop;

                o_rgb <= pixel_rgb;
            end if;
        end if;
    end process;

end architecture;
