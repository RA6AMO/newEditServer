-- Добавляет 10 записей в public.spindle_tool_holder_catalog
-- Распределение по типам:
-- - er_collet_chuck: 2
-- - power_chuck: 2
-- - hydraulic_chuck: 2
-- - shrink_fit_holder: 2
-- - weldon_holder: 2

INSERT INTO public.spindle_tool_holder_catalog (
    name,
    child_type_id,
    holder_type,
    manufacturer_code,
    coolant_through,
    max_rpm,
    runout_um,
    overall_length_mm,
    gauge_length_mm,
    body_diameter_mm,
    clamping_length_mm,
    nominal_clamping_diameter_mm,
    clamping_diameter_min_mm,
    clamping_diameter_max_mm,
    collet_series,
    nut_type,
    sealing_capable,
    torque_capacity_nm,
    slim_design,
    anti_pullout,
    set_screw_count,
    qty_on_stock,
    qty_in_use,
    notes,
    is_deleted
) VALUES
    ('Патрон цанговый ER32 HSK63A', 21001, 'er_collet_chuck', 'ER32-HSK63A-100', true, 24000, 3.000, 100.000, 65.000, 50.000, 45.000, 20.000, 2.000, 20.000, 'ER32', 'Стандартная гайка', true, NULL, NULL, NULL, NULL, 6, 2, 'Универсальный ER-патрон для фрезерных операций', false),
    ('Патрон цанговый ER40 BT40', 21001, 'er_collet_chuck', 'ER40-BT40-120', true, 18000, 4.000, 120.000, 72.000, 63.000, 50.000, 26.000, 3.000, 26.000, 'ER40', 'Балансированная гайка', true, NULL, NULL, NULL, NULL, 4, 1, 'Для тяжелых режимов и увеличенного диапазона зажима', false),
    ('Патрон силовой HSK63A D20', 21002, 'power_chuck', 'PCH-HSK63A-20-90', true, 20000, 3.000, 90.000, 60.000, 42.000, 35.000, 20.000, 20.000, 20.000, 'D20', 'Power nut', true, NULL, true, NULL, 0, 5, 1, 'Силовой патрон для стабильной черновой обработки', false),
    ('Патрон силовой BT40 D12 Slim', 21002, 'power_chuck', 'PCH-BT40-12-85', true, 25000, 3.000, 85.000, 52.000, 32.000, 28.000, 12.000, 12.000, 12.000, 'D12', 'Slim nut', true, NULL, true, NULL, 0, 4, 1, 'Компактный силовой патрон под малые диаметры инструмента', false),
    ('Патрон гидравлический HSK63A D12', 21003, 'hydraulic_chuck', 'HYD-HSK63A-12-100', true, 22000, 2.000, 100.000, 63.000, 42.000, 32.000, 12.000, 12.000, 12.000, 'D12', 'Hydraulic cap', true, 180.000, NULL, true, 0, 5, 2, 'Гидропатрон для чистовой обработки и малых биений', false),
    ('Патрон гидравлический BT40 D20', 21003, 'hydraulic_chuck', 'HYD-BT40-20-110', true, 18000, 3.000, 110.000, 68.000, 50.000, 38.000, 20.000, 20.000, 20.000, 'D20', 'Hydraulic cap', true, 260.000, NULL, true, 0, 3, 1, 'Гидропатрон для фрез до 20 мм', false),
    ('Патрон термоусадочный HSK63A D6', 21004, 'shrink_fit_holder', 'SF-HSK63A-06-80', false, 30000, 3.000, 80.000, 50.000, 18.000, 22.000, 6.000, 6.000, 6.000, 'D6', 'Shrink nose', NULL, 70.000, NULL, true, 0, 7, 2, 'Термопатрон для высокоскоростной обработки малым инструментом', false),
    ('Патрон термоусадочный HSK63A D12', 21004, 'shrink_fit_holder', 'SF-HSK63A-12-100', false, 25000, 3.000, 100.000, 63.000, 24.000, 30.000, 12.000, 12.000, 12.000, 'D12', 'Shrink nose', NULL, 140.000, NULL, true, 0, 5, 1, 'Термопатрон для высокоскоростного фрезерования', false),
    ('Оправка Weldon BT40 D16', 21005, 'weldon_holder', 'WEL-BT40-16-90', true, 16000, 5.000, 90.000, 56.000, 32.000, 35.000, 16.000, 16.000, 16.000, 'D16', 'Weldon side lock', false, 220.000, false, NULL, 2, 6, 2, 'Оправка Weldon с боковой фиксацией хвостовика', false),
    ('Оправка Weldon CAT40 D20', 21005, 'weldon_holder', 'WEL-CAT40-20-100', true, 14000, 5.000, 100.000, 62.000, 38.000, 40.000, 20.000, 20.000, 20.000, 'D20', 'Weldon side lock', false, 280.000, true, NULL, 2, 4, 1, 'Оправка Weldon для тяжелого фрезерования', false);
