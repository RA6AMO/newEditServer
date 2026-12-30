-- Add nullable neck geometry fields to legacy tool catalogs.
ALTER TABLE public.milling_tool_catalog
    ADD COLUMN neck_diameter_mm numeric(12,3),
    ADD COLUMN neck_length_mm numeric(12,3);

ALTER TABLE public.drilling_tool_catalog
    ADD COLUMN neck_diameter_mm numeric(12,3),
    ADD COLUMN neck_length_mm numeric(12,3);

ALTER TABLE public.reamer_tool_catalog
    ADD COLUMN neck_diameter_mm numeric(12,3),
    ADD COLUMN neck_length_mm numeric(12,3);

-- Positive-value checks for newly added nullable neck geometry fields.
ALTER TABLE public.milling_tool_catalog
    ADD CONSTRAINT chk_milling_tool_catalog_neck_diameter_positive
        CHECK (neck_diameter_mm IS NULL OR neck_diameter_mm > 0) NOT VALID,
    ADD CONSTRAINT chk_milling_tool_catalog_neck_length_positive
        CHECK (neck_length_mm IS NULL OR neck_length_mm > 0) NOT VALID;

ALTER TABLE public.drilling_tool_catalog
    ADD CONSTRAINT chk_drilling_tool_catalog_neck_diameter_positive
        CHECK (neck_diameter_mm IS NULL OR neck_diameter_mm > 0) NOT VALID,
    ADD CONSTRAINT chk_drilling_tool_catalog_neck_length_positive
        CHECK (neck_length_mm IS NULL OR neck_length_mm > 0) NOT VALID;

ALTER TABLE public.reamer_tool_catalog
    ADD CONSTRAINT chk_reamer_tool_catalog_neck_diameter_positive
        CHECK (neck_diameter_mm IS NULL OR neck_diameter_mm > 0) NOT VALID,
    ADD CONSTRAINT chk_reamer_tool_catalog_neck_length_positive
        CHECK (neck_length_mm IS NULL OR neck_length_mm > 0) NOT VALID;

-- Neck length plus flute length must fit within the known overall length.
ALTER TABLE public.milling_tool_catalog
    ADD CONSTRAINT chk_milling_tool_catalog_neck_length_vs_overall
        CHECK (
            neck_length_mm IS NULL
            OR overall_length_mm IS NULL
            OR neck_length_mm + COALESCE(flute_length_mm, 0) <= overall_length_mm
        ) NOT VALID;

ALTER TABLE public.drilling_tool_catalog
    ADD CONSTRAINT chk_drilling_tool_catalog_neck_length_vs_overall
        CHECK (
            neck_length_mm IS NULL
            OR overall_length_mm IS NULL
            OR neck_length_mm + COALESCE(flute_length_mm, 0) <= overall_length_mm
        ) NOT VALID;

ALTER TABLE public.reamer_tool_catalog
    ADD CONSTRAINT chk_reamer_tool_catalog_neck_length_vs_overall
        CHECK (
            neck_length_mm IS NULL
            OR overall_length_mm IS NULL
            OR neck_length_mm + COALESCE(flute_length_mm, 0) <= overall_length_mm
        ) NOT VALID;

-- Validate existing families only when geometry changes, preserving legacy balances.
CREATE FUNCTION check_neck_lengths() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
 IF NEW.neck_length_mm + coalesce(NEW.flute_length_mm,0) > NEW.overall_length_mm THEN
   RAISE EXCEPTION 'Длина режущей части и обнижения больше общей длины' USING ERRCODE='23514';
 END IF;
 RETURN NEW;
END $$;
CREATE TRIGGER neck_lengths BEFORE INSERT OR UPDATE OF neck_length_mm,flute_length_mm,overall_length_mm
 ON special_milling_tool_catalog FOR EACH ROW EXECUTE FUNCTION check_neck_lengths();
CREATE TRIGGER neck_lengths BEFORE INSERT OR UPDATE OF neck_length_mm,flute_length_mm,overall_length_mm
 ON thread_milling_tool_catalog FOR EACH ROW EXECUTE FUNCTION check_neck_lengths();
-- For milling subtypes 1001-1003 the neck must be thinner than the cutting part.
ALTER TABLE public.milling_tool_catalog
    ADD CONSTRAINT chk_milling_tool_catalog_neck_diameter_vs_cutting
        CHECK (
            child_type_id IS NULL
            OR child_type_id NOT IN (1001, 1002, 1003)
            OR neck_diameter_mm IS NULL
            OR cutting_diameter_mm IS NULL
            OR neck_diameter_mm < cutting_diameter_mm
        ) NOT VALID;
